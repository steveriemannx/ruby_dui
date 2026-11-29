// dui Ruby bindings -- native extension module.
//
// Everything Ruby-facing is defined here, in one place, so the registration order is
// visible rather than scattered across the binding files.

#include "dui_ruby.h"
#include "api_binders.h"
#include "base_asserts.h"

#include "register_all.inc"

#include <dui/dui.h>

#include <cstdint>
#include <string>

namespace dui_ruby
{

// Declared in the files that define them. Keeping the declarations here rather than in
// a header is deliberate: the module is the only caller.
void BindTypes(Rice::Module& m);
void BindCore(Rice::Module& m);
void BindWindow(Rice::Module& m);
void BindLayout(Rice::Module& m);
void BindUtils(Rice::Module& m);
void BindImage(Rice::Module& m);
void BindManagers(Rice::Module& m);
void BindMenu(Rice::Module& m);

namespace
{

VALUE g_dead_object_error = Qnil;

} // namespace

} // namespace dui_ruby

#if defined(_WIN32)
#define DUI_RUBY_EXPORT __declspec(dllexport)
#else
#define DUI_RUBY_EXPORT __attribute__((visibility("default")))
#endif

extern "C" DUI_RUBY_EXPORT void Init__native()
{
    using namespace dui_ruby;

    Rice::Module m = Rice::define_module("Dui");

    g_dead_object_error = rb_define_class_under(m, "DeadObjectError", rb_eRuntimeError);
    rb_define_const(m, "VERSION",
                    rb_utf8_str_new_cstr("0.1.0"));
    // The platform this extension was compiled for: macos, windows, linux-x11,
    // linux-wayland, freebsd-x11 or freebsd-wayland. The tests consult it to know
    // which dui backend features exist (see tests/helper.rb).
    rb_define_const(m, "PLATFORM",
                    rb_utf8_str_new_cstr(DUI_RUBY_PLATFORM_NAME));

    // A DeadObjectError raised from a binding has to arrive as Dui::DeadObjectError,
    // not as the opaque RuntimeError Rice would otherwise produce. The handler runs
    // inside Rice's catch block, so `throw;` rethrows the original exception and lets
    // Rice's own std::exception handling take it, exactly as the default handler does.
    Rice::detail::Registries::instance.handlers.set([]() {
        try
        {
            throw;
        }
        catch (const DeadObjectError& error)
        {
            throw Rice::Exception(g_dead_object_error, "%s", error.what());
        }
    });

    InitRegistry();

    // Order matters: Rice resolves a declared base by looking it up in its type
    // registry, so bases must be registered before their derived classes.
    // EventArgs and the value types first, then Window -> Control/Box -> the generated
    // leaves, whose order the generator topologically sorts so no class precedes its
    // base.
    BindTypes(m);
    BindWindow(m);
    BindCore(m);
    RegisterGeneratedControls(m);
    BindLayout(m);
    BindMenu(m);
    BindManagers(m);
    BindUtils(m);
    BindImage(m);

    // ---- application lifetime --------------------------------------------
    m.define_singleton_function("startup", [](const std::string& resource_dir) -> bool {
        return Startup(resource_dir);
    }, Rice::Arg("resource_dir"),
       "Initialise dui global resources. Call once, from the main thread, before any "
       "window. resource_dir must be absolute.");

    m.define_singleton_function("run", &Run,
        "Run the message loop until the last window closes or quit is called. Releases "
        "the GVL while it runs.");

    m.define_singleton_function("set_timer", &SetTimer, Rice::Arg("callable"),
        Rice::Arg("interval_ms"), Rice::Arg("repeat") = -1, Rice::Arg("owner") = Rice::Object(Qnil),
        "Call callable() every interval_ms, on the UI thread. repeat=-1 means forever; "
        "owner, if given, is a control or window the timer dies with. Returns a timer id "
        "for kill_timer.");

    m.define_singleton_function("kill_timer", &KillTimer, Rice::Arg("timer_id"));

    m.define_singleton_function("quit", &Quit);

    m.define_singleton_function("post_to_ui", &PostToUI, Rice::Arg("callable"),
        "Queue callable() to run on the UI thread. This is how a background Ruby thread "
        "should reach the UI -- dui is single-threaded.");

    m.define_singleton_function("shutdown", &Shutdown);

    m.define_singleton_function("is_in_ui_thread", &IsUIThread);

    // ---- introspection, for tests ----------------------------------------
    m.define_singleton_function("_guard_size", &GuardSize);
    m.define_singleton_function("_sweep", &Sweep);
    m.define_singleton_function("_callback_count", &CallbackCount);
    m.define_singleton_function("_window_count", &WindowCount);
    m.define_singleton_function("_clear_registry", &ClearRegistry);

    // Internal test hook, and the only way to reach the riskiest path in these
    // bindings. Code running from Ruby always holds the GVL, so a handler fired from
    // Ruby cannot exercise what a real input event does: dui dispatching from the
    // message loop, where run() has released the GVL. This posts a task that fires an
    // event with no rb_thread_call_with_gvl wrapper, which reproduces exactly that.
    m.define_singleton_function("_fire_event_without_gvl", [](Rice::Object control,
                                                              const std::string& name) {
        ui::Control* target = Rice::detail::From_Ruby<ui::Control*>().convert(
            control.value());
        const ui::EventType type = ui::EventUtils::StringToEventType(name);
        if (type == ui::kEventNone)
        {
            throw Rice::Exception(rb_eArgError, "unknown dui event name: %s",
                                  name.c_str());
        }
        ui::GlobalManager::Instance().Thread().PostTask(ui::kThreadUI, [target, type]() {
            target->SendEvent(type, 0, 0); // no GVL wrapper: the point of the hook
        });
    }, Rice::Arg("control"), Rice::Arg("event_name"),
       "Internal: fire an event from the UI thread with the GVL released.");
}
