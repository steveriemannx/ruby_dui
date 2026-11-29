#include "dui_ruby.h"

#include <atomic>
#include <cstdint>
#include <stdexcept>
#include <thread>

#if defined(__APPLE__)
#include <pthread.h>
#endif

namespace dui_ruby
{

namespace
{

/** The window-less host for the message loop.
 *
 * OnInit/OnCleanup are empty on purpose. In a C++ application they are where the app
 * builds its main window and where it calls Shutdown; here Ruby owns both of those, in
 * whatever order fits the program.
 */
class RubyUiThread final : public ui::FrameworkThread
{
public:
    RubyUiThread() : ui::FrameworkThread("ruby-dui-ui", ui::kThreadUI) {}

    void Pump() { RunMessageLoop(false); }

protected:
    void OnInit() override {}
    void OnCleanup() override {}
};

RubyUiThread* g_app = nullptr;
std::thread::id g_ui_thread;
bool g_ui_thread_known = false;
bool g_was_started = false;
bool g_was_shut_down = false;
bool g_gvl_released = false;

bool OnMainThread()
{
#if defined(__APPLE__)
    // AppKit only tolerates window and application calls from the process's main
    // thread, and dui's macOS backend reacts to an off-main-thread call with
    // dispatch_sync(main queue) -- which deadlocks rather than failing, because the
    // main thread is the one waiting.
    return pthread_main_np() != 0;
#else
    return true;
#endif
}

/** Create the message-loop host if it does not exist yet.
 *
 * Done at startup rather than at run(), because a FrameworkThread built with kThreadUI
 * registers itself with ThreadManager in its *constructor*. Until that has happened,
 * ThreadManager::PostTask(kThreadUI, ...) finds no thread -- so post_to_ui could not
 * queue anything until the loop was already running, which is the one moment it is
 * least useful.
 */
void EnsureMessageLoopHost()
{
    if (g_app == nullptr)
    {
        g_app = new RubyUiThread();
    }
}

void* PumpWithoutGvl(void* argument)
{
    // The flag is read by registry.cpp's WithGvl: while it is set, a callback arriving
    // on this thread has to re-acquire the GVL through rb_thread_call_with_gvl.
    g_gvl_released = true;
    static_cast<RubyUiThread*>(argument)->Pump();
    g_gvl_released = false;
    return nullptr;
}

template <class T>
T* TryCastControl(Rice::Object object)
{
    if (object.is_nil())
    {
        return nullptr;
    }
    if (!rb_obj_is_kind_of(object.value(), Rice::Data_Type<T>::klass().value()))
    {
        return nullptr;
    }
    return Rice::detail::From_Ruby<T*>().convert(object.value());
}

} // namespace

bool Startup(const std::string& resource_dir)
{
    if (g_was_shut_down)
    {
        throw std::runtime_error("Dui.startup() after Dui.shutdown(); global state is gone");
    }
    if (g_was_started)
    {
        throw std::runtime_error("Dui.startup() called twice; it initialises one application");
    }

    const std::thread::id current = std::this_thread::get_id();
    if (g_ui_thread_known && current != g_ui_thread)
    {
        throw std::runtime_error(
            "Dui.startup() must be called on the thread that will call Dui.run()");
    }
    if (!OnMainThread())
    {
        throw std::runtime_error("Dui.startup() must be called from the main thread");
    }

    g_ui_thread = current;
    g_ui_thread_known = true;

    EnsureMessageLoopHost();

    g_was_started = ui::GlobalManager::Instance().Startup(
        ui::LocalFilesResParam(ui::FilePath(resource_dir)));
    return g_was_started;
}

void Run()
{
    if (!g_was_started)
    {
        throw std::runtime_error("Dui.run() before Dui.startup()");
    }
    RequireUIThread();
    EnsureMessageLoopHost();

    rb_thread_call_without_gvl(PumpWithoutGvl, g_app, nullptr, nullptr);

    // RunMessageLoop() unregisters the thread identifier on the way out, so tearing
    // the host down here is safe.
    delete g_app;
    g_app = nullptr;

    // Anything the loop left behind: wrappers for windows whose owner outlived them,
    // and callbacks whose owning control is gone. Live owners keep their handlers, so
    // a window that survived (post_quit_msg_when_closed(False)) still works.
    SweepCallbacks();
    Sweep();
}

void Quit()
{
    ui::WindowBase::PostQuitMsg(0);
}

void Shutdown()
{
    RequireUIThread();

    if (WindowCount() != 0)
    {
        rb_warn("Dui.shutdown() called while windows are still open; they were not destroyed");
    }

    ClearRegistry();
    Sweep();

    ui::GlobalManager::Instance().Shutdown();
    g_was_shut_down = true;
}

void RequireUIThread()
{
    if (!g_ui_thread_known)
    {
        return; // Nothing to compare against yet; startup() will establish it.
    }
    if (std::this_thread::get_id() != g_ui_thread)
    {
        throw std::runtime_error(
            "dui: this call must be made on the UI thread (the one that called Dui.run())");
    }
}

bool IsUIThread()
{
    return g_ui_thread_known && std::this_thread::get_id() == g_ui_thread;
}

bool IsGvlReleased()
{
    return g_gvl_released;
}

void MarkGvlReleased(bool released)
{
    g_gvl_released = released;
}

std::uint64_t PostToUI(Rice::Object callable)
{
    const std::uint64_t id = AddCallback(callable, nullptr);

    // The task captures only the id. Holding the VALUE in the closure would mean
    // releasing it wherever dui discards the task, which may be a thread without the
    // GVL -- the same reason the event bridge works this way.
    const std::size_t task_id = ui::GlobalManager::Instance().Thread().PostTask(
        ui::kThreadUI,
        [id]() {
            Rice::Object callable = GetCallback(id);
            if (!callable.is_nil())
            {
                RunRubyCallback(callable.value());
            }
            RemoveCallback(id);
        });

    if (task_id == 0)
    {
        RemoveCallback(id);
        throw std::runtime_error("dui: failed to post the task to the UI thread");
    }

    return id;
}

std::uint64_t SetTimer(Rice::Object callable, unsigned interval_ms, int repeat,
                       Rice::Object owner)
{
    RequireUIThread();

    // The timer's weak flag is its cancellation token: dui drops the timer as soon as
    // the flag expires. With an owner that happens when the owner dies; without one it
    // has to be a flag that never expires.
    std::weak_ptr<ui::WeakFlag> flag = KeepAliveFlag();
    const void* owner_key = nullptr;

    if (!owner.is_nil())
    {
        if (auto* control = TryCastControl<ui::Control>(owner))
        {
            RequireLive(control);
            flag = static_cast<ui::SupportWeakCallback*>(control)->GetWeakFlag();
            owner_key = static_cast<const void*>(control);
        }
        else if (auto* window = TryCastControl<ui::WindowImplBase>(owner))
        {
            RequireLive(window);
            flag = static_cast<ui::SupportWeakCallback*>(window)->GetWeakFlag();
            owner_key = static_cast<const void*>(window);
        }
        else
        {
            throw Rice::Exception(rb_eTypeError,
                                  "timer owner must be a dui control or window");
        }
    }

    const std::uint64_t callback_id = AddCallback(callable, owner_key);

    const std::size_t timer_id = ui::GlobalManager::Instance().Timer().AddTimer(
        flag,
        [callback_id]() {
            Rice::Object callable = GetCallback(callback_id);
            if (!callable.is_nil())
            {
                RunRubyCallback(callable.value());
            }
        },
        interval_ms, repeat);

    if (timer_id == 0)
    {
        RemoveCallback(callback_id);
        throw std::runtime_error("dui: could not create the timer");
    }

    NoteTimer(timer_id, callback_id);
    return timer_id;
}

bool KillTimer(std::uint64_t timer_id)
{
    RequireUIThread();

    ui::GlobalManager::Instance().Timer().RemoveTimer(static_cast<std::size_t>(timer_id));
    const std::uint64_t callback_id = TakeTimer(timer_id);
    return callback_id != 0 && RemoveCallback(callback_id);
}

} // namespace dui_ruby
