// Shared plumbing for the Ruby bindings: liveness tracking, the callback registry,
// application lifetime, and the helpers generated bindings call into.
//
// The shape of this file is the one pydui uses, adapted to Rice and the Ruby C API:
//
//   * dui owns every window and control, so a Ruby wrapper is a pure handle and can
//     outlive the object it points at. Every bound method resolves its receiver
//     through RequireLive(), which checks dui's own weak flag.
//   * Handlers are stored Ruby-side and referenced by an integer, never captured in
//     the C++ lambda dui stores -- a captured VALUE would be released inside the
//     message loop, where the GVL has been handed away.
//   * The message loop runs with the GVL released, so a handler fired from it has to
//     re-acquire the GVL. A callback fired while Ruby is driving (during CreateWnd,
//     or from send_event) already holds it.

#ifndef DUI_RUBY_DUI_RUBY_H_
#define DUI_RUBY_DUI_RUBY_H_

#include <rice/rice.hpp>
#include <rice/stl.hpp>

#include <dui/dui.h>

#include <ruby/thread.h>

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <stdexcept>
#include <string>
#include <typeindex>
#include <typeinfo>

namespace dui_ruby
{

/** Raised when a Ruby wrapper is used after dui destroyed its C++ object.
 *
 * Deliberately not a plain RuntimeError: a lifetime problem reads very differently
 * from a bad argument, and the generator's whole design exists to make this the one
 * failure a stale wrapper can produce.
 */
class DeadObjectError : public std::runtime_error
{
public:
    DeadObjectError() : std::runtime_error("dui object has been destroyed") {}
};

// ---------------------------------------------------------------------------
// Liveness
// ---------------------------------------------------------------------------

/** Record an object's liveness token.
 *
 * `object` is the control-lineage pointer, used only as a hash key -- it is compared,
 * never dereferenced, so an entry for a freed object is harmless. `flag` must already
 * be extracted: converting to the virtual SupportWeakCallback base reads the object's
 * memory, which is legal only while it is alive.
 */
void Note(const void* object, std::weak_ptr<ui::WeakFlag> flag);

/** Whether the object recorded at this address is still alive. Safe on freed address. */
bool Alive(const void* object);

/** Drop records whose object is gone. Amortised inside Note(). */
void Sweep();

std::size_t GuardSize();

/** Install the liveness token for a freshly constructed object, if it has one.
 *
 * Types outside dui's weak-callback hierarchy are the value-like ones (EventArgs,
 * FilePath) that get copied rather than referenced, so they cannot go stale.
 */
template <class T>
void NoteIfTracked(T* object)
{
    if constexpr (std::is_base_of_v<ui::SupportWeakCallback, T>)
    {
        auto* tracked = static_cast<ui::SupportWeakCallback*>(object);
        Note(static_cast<const void*>(object), tracked->GetWeakFlag());
    }
}

/** Raise unless the caller is on the UI thread.
 *
 * Every entry point that touches dui state calls this, directly or through
 * RequireLive(). It matters because Run() releases the GVL, which leaves other Ruby
 * threads free to call into dui while the loop is running -- and dui asserts the UI
 * thread in dozens of places.
 */
void RequireUIThread();

/** Throw DeadObjectError unless the object recorded at this address is alive.
 *
 * Every bound method the generator emits starts with this. The receiver has already
 * been unwrapped from the Ruby wrapper by Rice at that point, so only its address is
 * touched -- never the storage of a destroyed object.
 *
 * It also enforces the single-threaded contract: dui is not thread-safe, so a call
 * made off the UI thread has to fail here rather than corrupt a window's state.
 */
template <class T>
void RequireLive(T* object)
{
    if (object != nullptr && !Alive(static_cast<const void*>(object)))
    {
        throw DeadObjectError();
    }
    RequireUIThread();
}

// ---------------------------------------------------------------------------
// Application lifetime (app.cpp)
// ---------------------------------------------------------------------------

/** Initialise dui's global state. Must run on the UI thread, before any window. */
bool Startup(const std::string& resource_dir);

/** Pump the message loop until the last window closes or Quit() is called.
 *
 * Releases the GVL for the duration: the pump never touches Ruby, and holding the GVL
 * across it would freeze every other Ruby thread for as long as the application is
 * open. Callbacks re-acquire it on the way back in.
 */
void Run();

void Quit();

void Shutdown();

bool IsUIThread();

/** Whether the UI thread is currently inside Run(), with the GVL released. */
bool IsGvlReleased();

void MarkGvlReleased(bool released);

/** Queue a Ruby callable to run on the UI thread. Returns the task id. */
std::uint64_t PostToUI(Rice::Object callable);

/** Start a timer. repeat < 0 means forever; owner may be a control or window. */
std::uint64_t SetTimer(Rice::Object callable, unsigned interval_ms, int repeat,
                       Rice::Object owner);

bool KillTimer(std::uint64_t timer_id);

// ---------------------------------------------------------------------------
// Callback and window registry (registry.cpp)
// ---------------------------------------------------------------------------

/** Create the Ruby-side tables. Called once from Init__native. */
void InitRegistry();

/** Register a Ruby callable. `owner` may be null; it is used only to drop the entry
 * once the owner dies, so a bound method does not pin its receiver forever.
 *
 * Returns an id that doubles as dui's EventCallbackID.
 */
std::uint64_t AddCallback(Rice::Object callable, const void* owner);

bool RemoveCallback(std::uint64_t id);
bool HasCallback(std::uint64_t id);
Rice::Object GetCallback(std::uint64_t id);

/** Drop callbacks whose owner control is gone. */
void SweepCallbacks();

/** Drop everything. Safe to call repeatedly; shutdown() and the atexit hook both do. */
void ClearRegistry();

std::size_t CallbackCount();

/** A weak flag that never expires, for timers with no owner.
 *
 * dui reads an expired flag as "cancelled", and a default-constructed weak_ptr is
 * already expired -- so an ownerless timer handed one would vanish on its first poll.
 */
std::weak_ptr<ui::WeakFlag> KeepAliveFlag();

void NoteTimer(std::uint64_t dui_timer_id, std::uint64_t callback_id);
std::uint64_t TakeTimer(std::uint64_t dui_timer_id);

/** Keep a resource buffer alive for the process lifetime (startup_memory). */
void PinResources(Rice::Object buffer);

/** Build the dui callback for a registered callable. Captures the id and nothing
 * else; re-acquires the GVL when the message loop is the caller. */
ui::EventCallback MakeEventBridge(std::uint64_t id);

/** Run a Ruby callable from C++, taking the GVL only if this thread gave it away. */
void RunRubyCallback(VALUE callable);

/** Run arbitrary Ruby-touching code, taking the GVL only if this thread gave it away.
 *
 * The virtual trampoline uses this: dui calls OnInitWindow/CreateControl with the GVL
 * held (from CreateWnd) but OnPreCloseWindow/OnFinalMessage from inside the message
 * loop, where Run() released it.
 */
void RunWithGvl(const std::function<void()>& body);

/** Report a Ruby exception that arrived in a C++ callback path (an unraisable). */
void ReportRubyException();

// ---- windows ---------------------------------------------------------------

/** Keep a window's Ruby wrapper alive until the window dies.
 *
 * A strong reference, not a weak one: the trampoline dispatches every virtual
 * override back into this wrapper, so if Ruby dropped its own reference the window
 * would keep running with no way to reach the user's code.
 */
void OpenWindow(ui::WindowImplBase* window, Rice::Object self);

/** The live wrapper for a window, or nil. */
Rice::Object GetWindow(ui::WindowImplBase* window);

/** Drop the entry, called from the trampoline's OnFinalMessage before the delete. */
void CloseWindow(ui::WindowImplBase* window);

std::size_t WindowCount();

// ---------------------------------------------------------------------------
// Converting arguments
//
// Rice 4.12's own conversion for a *registered class* parameter does not survive a
// value of the wrong type: instead of raising TypeError it dereferences a null data
// type and takes the interpreter down. Every generated method whose signature mentions
// a dui class therefore takes a Rice::Object and goes through one of the helpers below,
// which check the Ruby class first.
// ---------------------------------------------------------------------------

/** Raise DeadObjectError for a layout Ruby has already released with free_layout. */
void RequireLayoutLive(ui::Layout* layout);

/** Whether the Ruby object is an instance of the registered class for T. */
template <class T>
bool IsInstanceOf(Rice::Object value)
{
    return !value.is_nil()
        && rb_obj_is_kind_of(value.value(), Rice::Data_Type<T>::klass().value()) != 0;
}

[[noreturn]] inline void RaiseWrongType(const char* expected, Rice::Object value)
{
    const char* actual = Rice::detail::protect(rb_obj_classname, value.value());
    throw Rice::Exception(rb_eTypeError, "expected %s, got %s", expected, actual);
}

/** A control argument: checked for its Ruby class and for liveness. */
template <class T>
T* ToControl(Rice::Object value)
{
    static_assert(std::is_base_of_v<ui::Control, T>,
                  "ToControl is for dui control classes");
    if (value.is_nil())
    {
        throw Rice::Exception(rb_eTypeError, "expected a dui Control, got nil");
    }
    if (!IsInstanceOf<T>(value))
    {
        RaiseWrongType("a dui Control", value);
    }
    T* object = Rice::detail::unwrap<T>(value.value(),
                                        Rice::Data_Type<T>::ruby_data_type(), false);
    RequireLive(object);
    return object;
}

/** A window argument: checked for its Ruby class and for liveness. */
template <class T>
T* ToWindow(Rice::Object value)
{
    static_assert(std::is_base_of_v<ui::WindowBase, T>,
                  "ToWindow is for dui window classes");
    if (value.is_nil())
    {
        throw Rice::Exception(rb_eTypeError, "expected a dui Window, got nil");
    }
    if (!IsInstanceOf<T>(value))
    {
        RaiseWrongType("a dui Window", value);
    }
    T* object = Rice::detail::unwrap<T>(value.value(),
                                        Rice::Data_Type<T>::ruby_data_type(), false);
    RequireLive(object);
    return object;
}

/** A layout argument: checked for its Ruby class and for the explicit-free guard. */
inline ui::Layout* ToLayout(Rice::Object value)
{
    if (value.is_nil())
    {
        throw Rice::Exception(rb_eTypeError, "expected a dui Layout, got nil");
    }
    if (!IsInstanceOf<ui::Layout>(value))
    {
        RaiseWrongType("a dui Layout", value);
    }
    auto* layout = Rice::detail::unwrap<ui::Layout>(
        value.value(), Rice::Data_Type<ui::Layout>::ruby_data_type(), false);
    RequireLayoutLive(layout);
    return layout;
}

namespace detail
{

/** Ruby's convenient spellings for the value types dui's setters take.
 *
 * A size, a position or a fixed dimension is a one-liner to write as a plain Ruby
 * value, and requiring `Dui::UiFixedInt.new(120)` at every `set_fixed_width` call would
 * be the sort of ceremony that makes an API tiring. The conversions are deliberately
 * narrow -- a number or an array of numbers, never anything implicit.
 */
template <class T>
bool FromRubyShorthand(Rice::Object value, T* out)
{
    const VALUE raw = value.value();

    if constexpr (std::is_same_v<T, ui::UiFixedInt>)
    {
        if (FIXNUM_P(raw))
        {
            *out = ui::UiFixedInt(NUM2INT(raw));
            return true;
        }
        return false;
    }
    else if constexpr (std::is_same_v<T, ui::UiEstInt>)
    {
        if (FIXNUM_P(raw))
        {
            *out = ui::UiEstInt(NUM2INT(raw));
            return true;
        }
        return false;
    }
    else if constexpr (std::is_same_v<T, ui::UiColor>)
    {
        if (FIXNUM_P(raw))
        {
            *out = ui::UiColor(static_cast<uint32_t>(NUM2UINT(raw)));
            return true;
        }
        return false;
    }
    else if constexpr (std::is_same_v<T, ui::UiSize>)
    {
        if (RB_TYPE_P(raw, T_ARRAY) && RARRAY_LEN(raw) == 2)
        {
            *out = ui::UiSize(NUM2INT(rb_ary_entry(raw, 0)),
                              NUM2INT(rb_ary_entry(raw, 1)));
            return true;
        }
        return false;
    }
    else if constexpr (std::is_same_v<T, ui::UiPoint>)
    {
        if (RB_TYPE_P(raw, T_ARRAY) && RARRAY_LEN(raw) == 2)
        {
            *out = ui::UiPoint(NUM2INT(rb_ary_entry(raw, 0)),
                               NUM2INT(rb_ary_entry(raw, 1)));
            return true;
        }
        return false;
    }
    else if constexpr (std::is_same_v<T, ui::UiRect> || std::is_same_v<T, ui::UiMargin>
                       || std::is_same_v<T, ui::UiPadding>)
    {
        if (RB_TYPE_P(raw, T_ARRAY) && RARRAY_LEN(raw) == 4)
        {
            *out = T(NUM2INT(rb_ary_entry(raw, 0)), NUM2INT(rb_ary_entry(raw, 1)),
                     NUM2INT(rb_ary_entry(raw, 2)), NUM2INT(rb_ary_entry(raw, 3)));
            return true;
        }
        return false;
    }
    else
    {
        (void)value;
        return false;
    }
}

} // namespace detail

/** A value-struct argument, copied. Accepts the Ruby shorthands above too. */
template <class T>
T ToStruct(Rice::Object value)
{
    if (IsInstanceOf<T>(value))
    {
        return *Rice::detail::unwrap<T>(value.value(),
                                        Rice::Data_Type<T>::ruby_data_type(), false);
    }

    T shorthand{};
    if (detail::FromRubyShorthand(value, &shorthand))
    {
        return shorthand;
    }

    RaiseWrongType("a dui value type", value);
}

/** A value-struct out-parameter: the reference is the Ruby object's own instance, so
 * dui's writes are visible to the caller. */
template <class T>
T& ToStructRef(Rice::Object value)
{
    if (!IsInstanceOf<T>(value))
    {
        RaiseWrongType("a dui value type", value);
    }
    return *Rice::detail::unwrap<T>(value.value(),
                                    Rice::Data_Type<T>::ruby_data_type(), false);
}

/** An enum argument. */
template <class T>
T ToEnum(Rice::Object value)
{
    if (!IsInstanceOf<T>(value))
    {
        RaiseWrongType("a dui enum", value);
    }
    return *Rice::detail::unwrap<T>(value.value(),
                                    Rice::Data_Type<T>::ruby_data_type(), false);
}

// ---------------------------------------------------------------------------
// Wrapping dui objects
// ---------------------------------------------------------------------------

/** Wrappers for the *dynamic* type of a control.
 *
 * pybind11 discovers the dynamic type of a returned pointer with typeid; Rice does
 * not, so a `Control*` handed back by FindControl would otherwise arrive as a
 * `Control` Ruby object and none of the Label methods would be reachable. Each
 * generated registration installs its own entry here, and WrapControl dispatches on
 * RTTI.
 */
using ControlWrapper = std::function<Rice::Object(ui::Control*)>;

void RegisterControlType(const std::type_info& type, ControlWrapper wrapper);

/** Wrap a Control* as its dynamic Ruby class, or as Control when unregistered. */
Rice::Object WrapControl(ui::Control* control);

/** Wrap any dui object pointer without ownership, recording its liveness first. */
template <class T>
Rice::Object Borrow(T* object)
{
    if (object == nullptr)
    {
        return Rice::Object(Qnil);
    }
    NoteIfTracked(object);
    return Rice::Data_Object<T>(object, /*isOwner=*/false);
}

/** Wrap a Window/WindowBase pointer.
 *
 * A Python-window subclass has a wrapper with a Ruby class of the user's making, so
 * the registry is consulted first; otherwise the static type is the right answer.
 */
Rice::Object WrapWindow(ui::Window* window);
Rice::Object WrapWindow(ui::WindowImplBase* window);
Rice::Object WrapWindow(ui::WindowBase* window);

/** Wrap a layout pointer; layouts are owned by their container. */
Rice::Object WrapLayout(ui::Layout* layout);

// ---------------------------------------------------------------------------
// Constructing controls
// ---------------------------------------------------------------------------

/** Resolve the Window a new control should be constructed against.
 *
 * Accepting a Box as well as a Window is a convenience: every control needs its
 * Window at construction, and a Box can supply its own.
 */
ui::Window* ResolveWindow(Rice::Object parent);

/** Apply a Ruby Hash of attribute names to values, the same vocabulary XML uses. */
void ApplyAttributes(ui::Control* control, Rice::Object attributes);

/** Construct a control the way pure-code mode does: new control, then attributes.
 *
 * The control is recorded in the liveness table while it is certainly alive, so a
 * wrapper held past the control's destruction can be told apart from a live one.
 */
template <class T>
Rice::Object MakeControl(Rice::Object parent, Rice::Object attributes)
{
    ui::Window* window = ResolveWindow(parent);
    T* control = new T(window);
    ApplyAttributes(control, attributes);
    NoteIfTracked(control);
    return Rice::Data_Object<T>(control, /*isOwner=*/false);
}

/** Attach a Ruby callable to one of dui's Attach* event methods.
 *
 * The C++ lambda captures only the integer id, for the reason spelled out on
 * AddCallback. This helper is what the generated bind_events entries call.
 */
template <class T, class AttachFn>
std::uint64_t AttachEvent(T* object, AttachFn attach, Rice::Object callable)
{
    if (!callable.value() || RTEST(callable.value()) == false)
    {
        throw Rice::Exception(rb_eTypeError, "handler must be a callable (got nil)");
    }
    if (!rb_respond_to(callable.value(), rb_intern("call")))
    {
        throw Rice::Exception(rb_eTypeError, "handler must respond to call");
    }
    const std::uint64_t id = AddCallback(callable, static_cast<const void*>(object));
    (object->*attach)(MakeEventBridge(id), static_cast<ui::EventCallbackID>(id));
    return id;
}

/** Detach by the id an attach_* returned. */
template <class T>
bool DetachEvent(T* object, std::uint64_t id)
{
    object->DetachEventByID(static_cast<ui::EventCallbackID>(id));
    return RemoveCallback(id);
}

/** The generated `attach_*` binder: one line per event, emitted by the generator.
 *
 * `attach` is dui's own Attach* member function, so the mapping back to the XML event
 * name is dui's rather than a table this project maintains.
 */
template <class T, class AttachFn>
void DefineEvent(Rice::Data_Type<T>& cls, const char* name, AttachFn attach)
{
    cls.define_method(name, [attach](T& self, Rice::Object callable) -> std::uint64_t {
        RequireLive(&self);
        return AttachEvent(&self, attach, callable);
    }, Rice::Arg("callable"));
}

/** Bind an event by its dui name, for the long tail of events without an Attach*. */
template <class T>
std::uint64_t AttachEventByName(T* object, const std::string& name, Rice::Object callable)
{
    const ui::EventType type = ui::EventUtils::StringToEventType(name);
    if (type == ui::kEventNone)
    {
        throw Rice::Exception(rb_eArgError, "unknown dui event name: %s", name.c_str());
    }
    const std::uint64_t id = AddCallback(callable, static_cast<const void*>(object));
    object->AttachEvent(type, MakeEventBridge(id), static_cast<ui::EventCallbackID>(id));
    return id;
}

} // namespace dui_ruby

#endif // DUI_RUBY_DUI_RUBY_H_
