// The hand-written per-class API, as templates, for the same reason pydui has them:
// every generated control inherits these, so binding them once on Control/Box (or on
// the classes that implement LabelOwner) is the difference between one implementation
// and a hundred copies.
//
// Every lambda starts with RequireLive. That is the only thing standing between a
// stale Ruby reference and a use-after-free, so it is not optional -- including on the
// hand-written bindings.

#ifndef DUI_RUBY_API_BINDERS_H_
#define DUI_RUBY_API_BINDERS_H_

#include "dui_ruby.h"

#include <dui/dui.h>

#include <cstdint>
#include <string>

namespace dui_ruby
{

/** The API every control carries through PlaceHolder. */
template <class T>
void BindPlaceholderApi(Rice::Data_Type<T>& cls)
{
    cls.define_method("get_name", [](T& self) -> std::string {
        RequireLive(&self);
        return self.GetName();
    });
    cls.define_method("set_name", [](T& self, const std::string& name) {
        RequireLive(&self);
        self.SetName(name);
    }, Rice::Arg("name"));
    cls.define_method("name", [](T& self) -> std::string {
        RequireLive(&self);
        return self.GetName();
    });
    cls.define_method("name=", [](T& self, const std::string& name) {
        RequireLive(&self);
        self.SetName(name);
    }, Rice::Arg("name"));

    cls.define_method("type", [](T& self) -> std::string {
        RequireLive(&self);
        return self.GetType();
    }, "The dui class name. Identical to the XML class attribute and to the Ruby "
       "class name.");

    cls.define_method("get_parent", [](T& self) -> Rice::Object {
        RequireLive(&self);
        return WrapControl(self.GetParent());
    }, "The containing Box, or nil for a window's root.");

    cls.define_method("get_window", [](T& self) -> Rice::Object {
        RequireLive(&self);
        return WrapWindow(self.GetWindow());
    }, "The Window this control belongs to.");

    cls.define_method("is_visible", [](T& self) -> bool {
        RequireLive(&self);
        return self.IsVisible();
    });
    cls.define_method("set_visible", [](T& self, bool visible) {
        RequireLive(&self);
        self.SetVisible(visible);
    }, Rice::Arg("visible"));

    cls.define_method("is_enabled", [](T& self) -> bool {
        RequireLive(&self);
        return self.IsEnabled();
    });
    cls.define_method("set_enabled", [](T& self, bool enabled) {
        RequireLive(&self);
        self.SetEnabled(enabled);
    }, Rice::Arg("enabled"));

    cls.define_method("set_mouse_enabled", [](T& self, bool enabled) {
        RequireLive(&self);
        self.SetMouseEnabled(enabled);
    }, Rice::Arg("enabled"));

    cls.define_method("set_float", [](T& self, bool floating) {
        RequireLive(&self);
        self.SetFloat(floating);
    }, Rice::Arg("floating"));

    cls.define_method("invalidate", [](T& self) {
        RequireLive(&self);
        self.Invalidate();
    });

    // Two wrappers can point at the same dui object -- find() and the reference a
    // control was created with are separate handles -- and Ruby's default equality is
    // wrapper identity. Comparing the C++ addresses is what makes find("x") equal the
    // object that was added, without an instance cache this binding would have to keep
    // correct across dui deleting objects.
    cls.define_method("==", [](T& self, Rice::Object other) -> bool {
        RequireLive(&self);
        if (!rb_obj_is_kind_of(other.value(),
                               Rice::Data_Type<ui::Control>::klass().value()))
        {
            return false;
        }
        return static_cast<ui::Control*>(&self)
            == Rice::detail::From_Ruby<ui::Control*>().convert(other.value());
    });
    cls.define_method("eql?", [](T& self, Rice::Object other) -> bool {
        RequireLive(&self);
        if (!rb_obj_is_kind_of(other.value(),
                               Rice::Data_Type<ui::Control>::klass().value()))
        {
            return false;
        }
        return static_cast<ui::Control*>(&self)
            == Rice::detail::From_Ruby<ui::Control*>().convert(other.value());
    });
    cls.define_method("hash", [](T& self) -> std::uint64_t {
        RequireLive(&self);
        return static_cast<std::uint64_t>(
            reinterpret_cast<std::uintptr_t>(static_cast<ui::Control*>(&self)));
    });
}

/** Control: attributes, lookup, focus, and the generic event paths. */
template <class T>
void BindControlApi(Rice::Data_Type<T>& cls)
{
    // The universal setter. Every XML attribute a control understands is reachable
    // here, which is what makes the Ruby surface as complete as the XML one without
    // binding a setter per property.
    cls.define_method("set_attribute", [](T& self, const std::string& name,
                                          const std::string& value) {
        RequireLive(&self);
        self.SetAttribute(name, value);
    }, Rice::Arg("name"), Rice::Arg("value"));

    cls.define_method("set_class", [](T& self, const std::string& name) {
        RequireLive(&self);
        self.SetClass(name);
    }, Rice::Arg("name"),
       "Apply a style class from the theme's global.xml, such as "
       "'btn_global_blue_80x30'.");

    // Qualified on purpose. ui::Box re-declares the coordinate-search overload of
    // FindControl, which hides the name-based one inherited from Control -- so an
    // unqualified call on a Box-derived type does not compile.
    cls.define_method("find", [](T& self, const std::string& name) -> Rice::Object {
        RequireLive(&self);
        return WrapControl(self.ui::Control::FindControl(name));
    }, Rice::Arg("name"), "Find a descendant control by name, or nil.");

    cls.define_method("set_tooltip_text", [](T& self, const std::string& text) {
        RequireLive(&self);
        self.SetToolTipText(text);
    }, Rice::Arg("text"));

    cls.define_method("set_focus", [](T& self) {
        RequireLive(&self);
        self.SetFocus();
    });
    cls.define_method("is_focused", [](T& self) -> bool {
        RequireLive(&self);
        return self.IsFocused();
    });

    cls.define_method("get_pos", [](T& self) -> Rice::Array {
        RequireLive(&self);
        const ui::UiRect rect = self.GetPos();
        Rice::Array result;
        result.push(rect.left);
        result.push(rect.top);
        result.push(rect.right);
        result.push(rect.bottom);
        return result;
    }, "Position as [left, top, right, bottom].");

    // The generic path. dui has 130-odd event types but only a few dozen with an
    // Attach* binder, so without this the rest -- select, value changed, and every
    // control-specific one -- would have no way in from Ruby at all.
    cls.define_method("attach_event", [](T& self, const std::string& name,
                                         Rice::Object callable) -> std::uint64_t {
        RequireLive(&self);
        return AttachEventByName(&self, name, callable);
    }, Rice::Arg("name"), Rice::Arg("callable"),
       "Bind a handler to any dui event by name -- 'select', 'value_changed', and the "
       "rest without an attach_* of their own. Returns an id for detach.");

    cls.define_method("detach", [](T& self, std::uint64_t id) -> bool {
        RequireLive(&self);
        return DetachEvent(&self, id);
    }, Rice::Arg("id"), "Remove a callback, by the id any attach_* returned.");

    cls.define_method("send_event", [](T& self, const std::string& name) {
        RequireLive(&self);
        const ui::EventType type = ui::EventUtils::StringToEventType(name);
        if (type == ui::kEventNone)
        {
            throw Rice::Exception(rb_eArgError, "unknown dui event name: %s",
                                  name.c_str());
        }
        // dui routes these two around SendEvent on purpose: Control::SendEventMsg
        // skips FireAllEvents for them, because the hover handler fires them itself
        // from the mouse-tracking path. Sending one here would run to completion and
        // deliver nothing, which is the least useful possible outcome, so say so.
        if (type == ui::kEventMouseEnter || type == ui::kEventMouseLeave)
        {
            throw Rice::Exception(
                rb_eArgError,
                "'%s' cannot be sent: dui fires mouse enter and leave from its own "
                "hover tracking, not through SendEvent. Move the pointer over the "
                "control instead.",
                name.c_str());
        }
        // Everything else goes through the same path a real input event would.
        self.SendEvent(type, 0, 0);
    }, Rice::Arg("name"));
}

// Box: the container operations, one binder per method.
//
// Split rather than grouped because dui makes some of them inaccessible on some
// classes, and which ones is a per-class decision. TreeView declares them private
// under a comment saying that is deliberate, and a VirtualListBox's items are virtual
// -- so those classes get the ones they can actually support and no more. The
// generator decides which to emit.

template <class T>
void BindBoxAddItem(Rice::Data_Type<T>& cls)
{
    cls.define_method("add_item", [](T& self, Rice::Object child) -> bool {
        RequireLive(&self);
        return self.AddItem(ToControl<ui::Control>(child));
    }, Rice::Arg("child"), "Append a control. The container takes ownership of it.");
}

template <class T>
void BindBoxRemoveItem(Rice::Data_Type<T>& cls)
{
    cls.define_method("remove_item", [](T& self, Rice::Object child) -> bool {
        RequireLive(&self);
        return self.RemoveItem(ToControl<ui::Control>(child));
    }, Rice::Arg("child"));
}

template <class T>
void BindBoxRemoveAllItems(Rice::Data_Type<T>& cls)
{
    cls.define_method("remove_all_items", [](T& self) {
        RequireLive(&self);
        self.RemoveAllItems();
    });
}

/** Shadow a container method that dui forbids on this class.
 *
 * Leaving it out of the class's own bindings is not enough: Ruby inherits, so a
 * TreeView would still reach ScrollBox's add_item through the base class, and the call
 * would dispatch virtually into TreeView::AddItem -- which dui implements as
 * `ASSERT(0); return false;`, an abort in a debug build. Rebinding the name here turns
 * that into a legible error instead of a crash.
 */
template <class T>
void BindBoxMethodForbidden(Rice::Data_Type<T>& cls, const char* method_name,
                            const char* explanation)
{
    const std::string name(method_name);
    const std::string why(explanation);
    cls.define_method(method_name,
        [name, why](T&, Rice::Object, Rice::Object) -> bool {
            throw Rice::Exception(rb_eRuntimeError,
                                  "%s is not available on this control: %s",
                                  name.c_str(), why.c_str());
        });
}

/** The text API for classes that implement LabelOwner.
 *
 * A real interface, not a base class: LabelOwner is what gives a control its text, and
 * the cast is a static one from the concrete type the generated registration knows.
 */
template <class T>
void BindLabelOwnerApi(Rice::Data_Type<T>& cls)
{
    cls.define_method("text", [](T& self) -> std::string {
        RequireLive(&self);
        return static_cast<ui::LabelOwner&>(self).GetText();
    }, "The control's text.");

    cls.define_method("text=", [](T& self, const std::string& value) {
        RequireLive(&self);
        static_cast<ui::LabelOwner&>(self).SetText(value);
    }, Rice::Arg("value"));

    cls.define_method("get_text", [](T& self) -> std::string {
        RequireLive(&self);
        return static_cast<ui::LabelOwner&>(self).GetText();
    });

    cls.define_method("set_text", [](T& self, const std::string& value) {
        RequireLive(&self);
        static_cast<ui::LabelOwner&>(self).SetText(value);
    }, Rice::Arg("text"));
}

/** The text API for classes that declare SetText themselves rather than through
 * LabelOwner. RichText's SetText returns bool and takes a redraw flag, Combo's returns
 * void and takes only the text; the difference is not worth two Ruby methods for.
 */
template <class T>
void BindDirectTextApi(Rice::Data_Type<T>& cls)
{
    cls.define_method("set_text", [](T& self, const std::string& value) {
        RequireLive(&self);
        self.SetText(value);
    }, Rice::Arg("text"));
}

/** The read-side counterpart, for classes that carry a ToString. */
template <class T>
void BindTextToStringProperty(Rice::Data_Type<T>& cls)
{
    cls.define_method("text", [](T& self) -> std::string {
        RequireLive(&self);
        return self.ToString();
    });
    cls.define_method("text=", [](T& self, const std::string& value) {
        RequireLive(&self);
        self.SetText(value);
    }, Rice::Arg("value"));
}

} // namespace dui_ruby

#endif // DUI_RUBY_API_BINDERS_H_
