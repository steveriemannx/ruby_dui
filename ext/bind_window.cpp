// Bindings for the window classes.
//
// The chain is WindowBase -> Window -> WindowImplBase. WindowBase and Window are
// registered because Rice resolves a declared base by looking it up, so the chain has
// to be complete -- and because WindowBase::INativeWindow is where it stops, that
// interface being internal and of no use to Ruby.
//
// WindowImplBase is the class Ruby subclasses, and the only one with a director
// trampoline.
//
// The API is split by where the methods actually live: window plumbing is on
// WindowBase, but the control-tree operations (find, attach_box) are on Window, which
// derives from it. Binding them together would not compile for WindowBase.
//
// The hundreds of dui-declared window methods are generated (gen/bind_hand_registered_
// methods.h) rather than written by hand, for the same reason the controls are.

#include "dui_ruby.h"
#include "ruby_window.h"

#include "bind_events.h"
#include "bind_hand_registered_methods.h"

#include <dui/dui.h>

#include <string>

namespace dui_ruby
{

namespace
{

/** The window plumbing, present on every window type. */
template <class T>
void BindWindowBaseApi(Rice::Data_Type<T>& cls)
{
    cls.define_method("create_wnd", [](T& self, const std::string& title, bool center) -> bool {
        // The Ruby-side initialize has already handed the wrapper to the registry; see
        // lib/dui/window.rb. That is the earliest moment the window is in use, and
        // CreateWnd is about to dispatch into Ruby through the trampoline, which needs
        // the wrapper held by the registry.
        RequireLive(&self);
        // CreateWnd is synchronous but not blocking: native window, renderer, control
        // tree and OnInitWindow all run before it returns, and it asserts the UI
        // thread. So it stays on the GVL -- the Ruby body of on_init_window runs
        // inside this call.
        return self.CreateWnd(nullptr, ui::WindowCreateParam(title, center));
    }, Rice::Arg("title"), Rice::Arg("center") = true,
       "Create the native window. Runs on_init_window before returning.");

    cls.define_method("show_window", [](T& self) -> bool {
        RequireLive(&self);
        return self.ShowWindow(ui::kSW_SHOW_NORMAL);
    });

    cls.define_method("close", [](T& self, int return_value) {
        RequireLive(&self);
        self.CloseWnd(return_value);
    }, Rice::Arg("return_value") = 0,
       "Ask the window to close. It is not destroyed here -- that happens later, on the "
       "message loop.");

    cls.define_method("set_window_size", [](T& self, int width, int height) {
        RequireLive(&self);
        self.SetWindowSize(width, height);
    }, Rice::Arg("width"), Rice::Arg("height"));

    cls.define_method("maximize_window", [](T& self) -> bool {
        RequireLive(&self);
        return self.ShowWindow(ui::kSW_SHOW_MAXIMIZED);
    }, "Maximize (on macOS: zoom) the window.");

    cls.define_method("restore_window", [](T& self) -> bool {
        RequireLive(&self);
        return self.ShowWindow(ui::kSW_RESTORE);
    }, "Restore the window from maximized or minimized state.");

    cls.define_method("minimize_window", [](T& self) -> bool {
        RequireLive(&self);
        return self.ShowWindow(ui::kSW_MINIMIZE);
    }, "Minimize the window.");

    cls.define_method("set_text", [](T& self, const std::string& text) {
        RequireLive(&self);
        self.SetText(text);
    }, Rice::Arg("text"));

    cls.define_method("update_window", [](T& self) {
        RequireLive(&self);
        self.UpdateWindow();
    });

    // See BindPlaceholderApi's operator==: wrappers are handles, so equality means the
    // same dui window rather than the same Ruby object.
    cls.define_method("==", [](T& self, Rice::Object other) -> bool {
        RequireLive(&self);
        if (!rb_obj_is_kind_of(other.value(),
                               Rice::Data_Type<ui::WindowBase>::klass().value()))
        {
            return false;
        }
        return static_cast<ui::WindowBase*>(&self)
            == Rice::detail::From_Ruby<ui::WindowBase*>().convert(other.value());
    });
}

/** The control-tree operations, which only exist from Window down. */
template <class T>
void BindWindowTreeApi(Rice::Data_Type<T>& cls)
{
    cls.define_method("post_quit_msg_when_closed", [](T& self, bool enabled) {
        RequireLive(&self);
        self.PostQuitMsgWhenClosed(enabled);
    }, Rice::Arg("enabled"),
       "Whether closing this window ends the message loop. Set this on the last "
       "window, or Dui.run never returns.");

    cls.define_method("invalidate_all", [](T& self) {
        RequireLive(&self);
        self.InvalidateAll();
    });

    cls.define_method("find", [](T& self, const std::string& name) -> Rice::Object {
        RequireLive(&self);
        return WrapControl(self.FindControl(name));
    }, Rice::Arg("name"), "Find a control anywhere in the window by name, or nil.");

    cls.define_method("attach_box", [](T& self, Rice::Object root) -> bool {
        RequireLive(&self);
        // The window takes over the root box from here and destroys it on teardown.
        return self.AttachBox(ToControl<ui::Box>(root));
    }, Rice::Arg("root"), "Make a Box the window's root. The window takes ownership.");
}

} // namespace

void BindWindow(Rice::Module& m)
{
    {
        auto cls = Rice::define_class_under<ui::WindowBase>(m, "WindowBase");
        BindWindowBaseApi(cls);
        // Bound on WindowBase, inherited by Window and every Ruby subclass of
        // WindowImplBase.
        BindWindowEvents(cls);
        BindWindowBaseOwnMethods(cls);
    }

    {
        auto cls = Rice::define_class_under<ui::Window, ui::WindowBase>(m, "Window");
        BindWindowTreeApi(cls);
        BindWindowOwnMethods(cls);
    }

    {
        // The one class Ruby subclasses. RubyWindowImplBase is the trampoline; Rice
        // recognises it by define_director rather than by being a base, so its position
        // among the template arguments does not matter.
        auto cls = Rice::define_class_under<ui::WindowImplBase, ui::Window>(m,
                                                                           "WindowImplBase");
        cls.define_director<RubyWindowImplBase>();
        cls.define_constructor(Rice::Constructor<RubyWindowImplBase, Rice::Object>(),
                               "Create a window. Override on_init_window to build its "
                               "contents.");
        BindWindowImplBaseOwnMethods(cls);
    }

    // Called from the Ruby-side initialize wrapper, because Rice's constructor is not
    // handed the object it is constructing.
    m.define_singleton_function("__bind_window", &BindWindowToRegistry,
                                Rice::Arg("window"));
}

} // namespace dui_ruby
