// The two tables that tie Ruby objects to dui objects, plus the GVL-aware bridge that
// carries events, timers and posted tasks from dui back into Ruby.
//
// Both tables store Ruby VALUEs. A C++ container of VALUEs would not be seen by Ruby's
// GC, so the tables are Ruby Hashes held in registered global addresses: Ruby marks
// them, and every access goes through the ordinary hash functions. That also means the
// destructor question pydui had to solve (a C++ static holding py::object would be
// destroyed after Py_Finalize) does not arise here -- the tables die with the
// interpreter, and ClearRegistry only forgets entries.
//
// GVL: every function in this file requires the GVL. Callers are Ruby entry points, or
// RunRubyCallback, which acquires it before calling in.

#include "dui_ruby.h"

#include <cstdio>
#include <cstring>
#include <unordered_map>

namespace dui_ruby
{

namespace
{

// Held in C global addresses so rb_gc_register_address can mark them. All are stable
// for the process lifetime; InitRegistry assigns them once.
VALUE g_callbacks = Qnil;   // id (Integer) -> callable
VALUE g_windows = Qnil;     // window pointer (Integer) -> wrapper
VALUE g_pinned = Qnil;      // Array of buffers dui reads through (startup_memory)

std::unordered_map<std::uint64_t, const void*> g_callback_owners;
std::unordered_map<std::uint64_t, std::uint64_t> g_timers;
std::shared_ptr<ui::WeakFlag> g_keep_alive_flag;
std::uint64_t g_next_id = 1;

VALUE WindowKey(ui::WindowImplBase* window)
{
    return ULL2NUM(static_cast<unsigned long long>(reinterpret_cast<std::uintptr_t>(window)));
}

/** Report a Ruby exception that arrived on a C++ callback path, and swallow it.
 *
 * dui's dispatcher is a plain loop over std::function with no try around it, so an
 * exception escaping the handler would unwind through dui's frames -- undefined
 * behaviour. Reporting it as an unraisable is what Ruby does for the same situation,
 * and it leaves the application running.
 */
void ReportRubyExceptionImpl()
{
    VALUE error = rb_errinfo();
    if (error == Qnil)
    {
        return;
    }
    rb_set_errinfo(Qnil);
    rb_warn("ruby_dui: exception in a dui callback: %" PRIsVALUE, error);
}

VALUE InvokeCallable(VALUE callable)
{
    return rb_funcall(callable, rb_intern("call"), 0);
}

void InvokeCallableProtected(VALUE callable)
{
    int state = 0;
    rb_protect(InvokeCallable, callable, &state);
    if (state != 0)
    {
        ReportRubyExceptionImpl();
    }
}

/** One event dispatch, carried through rb_protect and rb_thread_call_with_gvl. */
struct EventInvocation
{
    std::uint64_t id;
    const ui::EventArgs* args;
    bool handled;
};

VALUE InvokeEvent(VALUE data)
{
    auto* invocation = reinterpret_cast<EventInvocation*>(data);

    Rice::Object callable = GetCallback(invocation->id);
    if (callable.is_nil())
    {
        invocation->handled = false;
        return Qnil;
    }

    // A copy, owned by Ruby. EventArgs is a value type: dui only guarantees the
    // reference for the duration of the dispatch, and a handler may keep the object.
    Rice::Data_Object<ui::EventArgs> wrapper(new ui::EventArgs(*invocation->args),
                                             /*isOwner=*/true);
    VALUE result = rb_funcall(callable.value(), rb_intern("call"), 1, wrapper.value());

    // nil means "not handled", matching dui's own convention for a callback that
    // declines the event. Anything else follows Ruby truthiness.
    invocation->handled = !NIL_P(result) && RTEST(result) != 0;
    return Qnil;
}

void InvokeEventProtected(EventInvocation* invocation)
{
    int state = 0;
    rb_protect(InvokeEvent, reinterpret_cast<VALUE>(invocation), &state);
    if (state != 0)
    {
        invocation->handled = false;
        ReportRubyExceptionImpl();
    }
}

/** Call `body` with the GVL, acquiring it only if the UI loop handed it away. */
template <class Body>
void WithGvl(Body&& body)
{
    if (IsGvlReleased())
    {
        // rb_thread_call_with_gvl takes a plain void*, so the callable is copied onto
        // this stack frame for the duration of the synchronous call.
        using Callable = std::decay_t<Body>;
        Callable callable(std::forward<Body>(body));
        rb_thread_call_with_gvl(
            [](void* data) -> void* {
                (*static_cast<Callable*>(data))();
                return nullptr;
            },
            &callable);
    }
    else
    {
        body();
    }
}

} // namespace

void InitRegistry()
{
    g_callbacks = rb_hash_new();
    g_windows = rb_hash_new();
    g_pinned = rb_ary_new();

    // Registered once; the addresses are static and never reassigned.
    rb_gc_register_address(&g_callbacks);
    rb_gc_register_address(&g_windows);
    rb_gc_register_address(&g_pinned);
}

void ReportRubyException()
{
    ReportRubyExceptionImpl();
}

void RunRubyCallback(VALUE callable)
{
    WithGvl([callable]() { InvokeCallableProtected(callable); });
}

void RunWithGvl(const std::function<void()>& body)
{
    WithGvl(body);
}

std::uint64_t AddCallback(Rice::Object callable, const void* owner)
{
    if (g_callbacks == Qnil)
    {
        throw std::runtime_error("dui is not initialised");
    }
    if (callable.is_nil() || !rb_respond_to(callable.value(), rb_intern("call")))
    {
        throw Rice::Exception(rb_eTypeError, "handler must respond to call");
    }

    const std::uint64_t id = g_next_id++;
    rb_hash_aset(g_callbacks, ULL2NUM(id), callable.value());
    if (owner != nullptr)
    {
        g_callback_owners[id] = owner;
    }
    return id;
}

bool RemoveCallback(std::uint64_t id)
{
    g_callback_owners.erase(id);
    if (g_callbacks == Qnil)
    {
        return false;
    }
    const VALUE removed = rb_hash_delete(g_callbacks, ULL2NUM(id));
    return removed != Qnil;
}

bool HasCallback(std::uint64_t id)
{
    if (g_callbacks == Qnil)
    {
        return false;
    }
    return rb_hash_aref(g_callbacks, ULL2NUM(id)) != Qnil;
}

Rice::Object GetCallback(std::uint64_t id)
{
    if (g_callbacks == Qnil)
    {
        return Rice::Object(Qnil);
    }
    return Rice::Object(rb_hash_aref(g_callbacks, ULL2NUM(id)));
}

void SweepCallbacks()
{
    for (auto it = g_callback_owners.begin(); it != g_callback_owners.end();)
    {
        if (!Alive(it->second))
        {
            if (g_callbacks != Qnil)
            {
                rb_hash_delete(g_callbacks, ULL2NUM(it->first));
            }
            it = g_callback_owners.erase(it);
        }
        else
        {
            ++it;
        }
    }
}

void ClearRegistry()
{
    g_callback_owners.clear();
    g_timers.clear();
    if (g_callbacks != Qnil)
    {
        rb_hash_clear(g_callbacks);
    }
    if (g_windows != Qnil)
    {
        rb_hash_clear(g_windows);
    }
    // Deliberately not cleared: the resource manager may still be reading through
    // these buffers while dui tears down, and the process is ending anyway.
}

std::size_t CallbackCount()
{
    if (g_callbacks == Qnil)
    {
        return 0;
    }
    return static_cast<std::size_t>(RHASH_SIZE(g_callbacks));
}

std::weak_ptr<ui::WeakFlag> KeepAliveFlag()
{
    if (!g_keep_alive_flag)
    {
        g_keep_alive_flag = std::make_shared<ui::WeakFlag>();
    }
    return g_keep_alive_flag;
}

void NoteTimer(std::uint64_t dui_timer_id, std::uint64_t callback_id)
{
    g_timers[dui_timer_id] = callback_id;
}

std::uint64_t TakeTimer(std::uint64_t dui_timer_id)
{
    auto found = g_timers.find(dui_timer_id);
    if (found == g_timers.end())
    {
        return 0;
    }
    const std::uint64_t callback_id = found->second;
    g_timers.erase(found);
    return callback_id;
}

void PinResources(Rice::Object buffer)
{
    if (g_pinned != Qnil)
    {
        rb_ary_push(g_pinned, buffer.value());
    }
}

ui::EventCallback MakeEventBridge(std::uint64_t id)
{
    return [id](const ui::EventArgs& args) -> bool {
        // Reentrant-safe: when Ruby is already driving (CreateWnd -> OnInitWindow,
        // or a handler calling send_event) the GVL is held and WithGvl does nothing;
        // when the message loop dispatches, it is released and WithGvl re-acquires it.
        EventInvocation invocation{id, &args, false};
        WithGvl([&invocation]() { InvokeEventProtected(&invocation); });
        return invocation.handled;
    };
}

void OpenWindow(ui::WindowImplBase* window, Rice::Object self)
{
    if (window == nullptr || g_windows == Qnil)
    {
        return;
    }
    rb_hash_aset(g_windows, WindowKey(window), self.value());
}

Rice::Object GetWindow(ui::WindowImplBase* window)
{
    if (window == nullptr || g_windows == Qnil)
    {
        return Rice::Object(Qnil);
    }
    return Rice::Object(rb_hash_aref(g_windows, WindowKey(window)));
}

void CloseWindow(ui::WindowImplBase* window)
{
    if (window == nullptr || g_windows == Qnil)
    {
        return;
    }
    rb_hash_delete(g_windows, WindowKey(window));
}

std::size_t WindowCount()
{
    if (g_windows == Qnil)
    {
        return 0;
    }
    return static_cast<std::size_t>(RHASH_SIZE(g_windows));
}

} // namespace dui_ruby
