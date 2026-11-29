#include "ruby_window.h"

#include <utility>

namespace dui_ruby
{

namespace
{

/** A protected `receiver.method(*args)` call. */
struct RubyCall
{
    VALUE receiver;
    ID method;
    int argc;
    const VALUE* argv;
    VALUE result;
};

VALUE DoRubyCall(VALUE data)
{
    auto* call = reinterpret_cast<RubyCall*>(data);
    call->result = rb_funcallv(call->receiver, call->method, call->argc, call->argv);
    return call->result;
}

std::string StringResult(Rice::Object value)
{
    if (value.is_nil())
    {
        return {};
    }
    VALUE string_value = Rice::detail::protect(rb_obj_as_string, value.value());
    return Rice::String(string_value).str();
}

} // namespace

RubyWindowImplBase::RubyWindowImplBase(Rice::Object self) : Rice::Director(self) {}

RubyWindowImplBase::~RubyWindowImplBase() = default;

bool RubyWindowImplBase::InvokeOverride(const char* ruby_name, int argc,
                                        const VALUE* argv, Rice::Object* result)
{
    bool called = false;
    Rice::Object self = getSelf();

    // These virtuals are reached both with the GVL held (CreateWnd -> OnInitWindow,
    // called straight from Ruby) and with it released (the message loop, which Run()
    // enters without it), so the acquisition has to be conditional.
    RunWithGvl([&]() {
        const ID method = rb_intern(ruby_name);
        if (!rb_respond_to(self.value(), method))
        {
            return;
        }
        called = true;

        RubyCall call{self.value(), method, argc, argv, Qnil};
        int state = 0;
        rb_protect(DoRubyCall, reinterpret_cast<VALUE>(&call), &state);
        if (state != 0)
        {
            // An exception escaping here would unwind through dui's creation path,
            // which is not written for it.
            ReportRubyException();
            return;
        }
        if (result != nullptr)
        {
            *result = Rice::Object(call.result);
        }
    });

    return called;
}

void RubyWindowImplBase::InvokeVoidOverride(const char* ruby_name)
{
    InvokeOverride(ruby_name, 0, nullptr, nullptr);
}

std::string RubyWindowImplBase::GetSkinFolder()
{
    Rice::Object value;
    if (InvokeOverride("get_skin_folder", 0, nullptr, &value))
    {
        return StringResult(value);
    }
    return ui::WindowImplBase::GetSkinFolder();
}

std::string RubyWindowImplBase::GetSkinFile()
{
    Rice::Object value;
    if (InvokeOverride("get_skin_file", 0, nullptr, &value))
    {
        return StringResult(value);
    }
    return ui::WindowImplBase::GetSkinFile();
}

// Ruby first, C++ base unconditionally after.
//
// The order is not cosmetic: WindowImplBase::OnInitWindow() binds the caption buttons
// (closebtn/minbtn/maxbtn/restorebtn), which only exist once the control tree has been
// built, and a pure-code window builds that tree in the Ruby body. Running the base
// first would leave the window with no working caption buttons. This mirrors
// examples/hello_code/MainForm.cpp, which does its own work and calls
// BaseClass::OnInitWindow() last.
void RubyWindowImplBase::OnInitWindow()
{
    InvokeVoidOverride("on_init_window");
    ui::WindowImplBase::OnInitWindow();
}

void RubyWindowImplBase::OnInitLayout()
{
    InvokeVoidOverride("on_init_layout");
    ui::WindowImplBase::OnInitLayout();
}

void RubyWindowImplBase::OnPreCloseWindow()
{
    // Nothing to invalidate here: the control wrappers go dead on their own, because
    // their liveness token expires the moment dui destroys them. That happens a moment
    // after this returns, inside Window::FinalMessage -> ClearWindow.
    InvokeVoidOverride("on_pre_close_window");
    ui::WindowImplBase::OnPreCloseWindow();
}

void RubyWindowImplBase::OnCloseWindow()
{
    InvokeVoidOverride("on_close_window");
    ui::WindowImplBase::OnCloseWindow();
}

ui::Control* RubyWindowImplBase::CreateControl(const std::string& strClass)
{
    Rice::Object value;
    const VALUE argument = rb_utf8_str_new_cstr(strClass.c_str());
    if (InvokeOverride("create_control", 1, &argument, &value) && !value.is_nil())
    {
        try
        {
            return Rice::detail::From_Ruby<ui::Control*>().convert(value.value());
        }
        catch (const std::exception& error)
        {
            rb_warn("ruby_dui: create_control must return a dui Control or nil: %s",
                    error.what());
        }
    }
    return ui::WindowImplBase::CreateControl(strClass);
}

// Not dispatched into Ruby -- see the header for why.
//
// The sequence matters: release the registry's hold on the wrapper while the
// interpreter is healthy, then let the base run its own teardown. By the time this
// runs, ClearWindow() has already destroyed the entire control tree, so nothing here
// may touch a control.
void RubyWindowImplBase::OnFinalMessage()
{
    RunWithGvl([this]() {
        CloseWindow(this);
        Sweep();
    });
    ui::WindowImplBase::OnFinalMessage();
}

void BindWindowToRegistry(Rice::Object self)
{
    auto* window = Rice::detail::From_Ruby<ui::WindowImplBase*>().convert(self.value());

    // Keeps the wrapper alive for as long as the window: the trampoline dispatches
    // every virtual override back into it, so letting Ruby drop its own reference
    // would leave the window running with no way to reach the user's code.
    OpenWindow(window, self);

    // And make it possible to tell afterwards that it died. The window deletes itself
    // inside the message loop, so a Ruby reference held past that point dangles.
    NoteIfTracked(window);

    // dui deletes the window itself in OnFinalMessage, so Rice must not.
    Rice::detail::WrapperBase* wrapper = Rice::detail::getWrapper(self.value());
    if (wrapper != nullptr)
    {
        wrapper->setOwner(false);
    }
}

} // namespace dui_ruby
