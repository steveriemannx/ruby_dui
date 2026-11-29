// Bindings for the event payload and the two control classes every other one derives
// from. The remaining ~113 come from tools/gen_bindings.rb -- see ext/gen/.
//
// Control and Box are hand-written rather than generated because the generated code
// declares them as bases: Rice resolves a declared base by looking it up at
// registration time, so these have to exist first.
//
// The registered Ruby class name is the same string Control::GetType() returns and the
// same one XML uses for the class attribute, so `instance.type == instance.class.name`
// holds across the whole API.

#include "dui_ruby.h"
#include "api_binders.h"
#include "bind_box_layout.h"

#include "bind_events.h"
#include "bind_hand_registered_methods.h"

#include <dui/dui.h>

#include <string>

namespace dui_ruby
{

void BindCore(Rice::Module& m)
{
    // ---- events ----------------------------------------------------------
    //
    // Bound by value. The event bridge copies the EventArgs before handing it to Ruby,
    // so a handler receives an ordinary object it can hold on to, and the sender
    // pointer inside it is checked rather than assumed.
    {
        auto cls = Rice::define_class_under<ui::EventArgs>(m, "EventArgs");
        cls.define_method("event_name", [](ui::EventArgs& self) -> std::string {
            return ui::EventUtils::EventTypeToString(self.eventType);
        }, "The event's name, e.g. 'click'.");
        cls.define_method("event_type", [](ui::EventArgs& self) -> ui::EventType {
            return self.eventType;
        });
        cls.define_method("sender", [](ui::EventArgs& self) -> Rice::Object {
            // A handler can outlive its sender, and EventArgs tracks that.
            if (self.IsSenderExpired())
            {
                return Rice::Object(Qnil);
            }
            return WrapControl(self.GetSender());
        }, "The control that raised the event, or nil if it is already gone.");
        cls.define_method("w_param", [](ui::EventArgs& self) { return self.wParam; });
        cls.define_method("l_param", [](ui::EventArgs& self) { return self.lParam; });
        cls.define_method("event_data", [](ui::EventArgs& self) { return self.eventData; });
        cls.define_method("modifier_key", [](ui::EventArgs& self) { return self.modifierKey; });
        cls.define_method("pt_mouse", [](ui::EventArgs& self) -> Rice::Array {
            Rice::Array result;
            result.push(self.ptMouse.x);
            result.push(self.ptMouse.y);
            return result;
        });
        cls.define_method("to_s", [](ui::EventArgs& self) -> std::string {
            return "<dui.EventArgs " + ui::EventUtils::EventTypeToString(self.eventType) + ">";
        });
        cls.define_method("inspect", [](ui::EventArgs& self) -> std::string {
            return "<dui.EventArgs " + ui::EventUtils::EventTypeToString(self.eventType) + ">";
        });
    }

    // ---- the control tree root -------------------------------------------
    //
    // PlaceHolder is deliberately not bound. It is the class that inherits
    // SupportWeakCallback *virtually*, and registering it would only add a virtual base
    // for Rice to reason about -- nothing in Ruby needs it, since every method it
    // carries is reachable through Control.
    {
        auto cls = Rice::define_class_under<ui::Control>(m, "Control");
        cls.define_singleton_function("__create", &MakeControl<ui::Control>,
                                     "Create a Control. Attributes are applied as dui "
                                     "attributes.");
        BindPlaceholderApi(cls);
        BindControlApi(cls);
        // The event binders, bound here rather than per class: every control inherits
        // them, so emitting them a hundred times would be the same lambdas repeated.
        BindControlEvents(cls);
        // Control's own methods -- which is mostly PlaceHolder's, since PlaceHolder has
        // no Rice class of its own. This is the sizing and layout API every control
        // inherits: set_fixed_width, set_margin, set_padding, set_halign and the rest.
        BindControlOwnMethods(cls);

        RegisterControlType(typeid(ui::Control), [](ui::Control* control) -> Rice::Object {
            return Rice::Data_Object<ui::Control>(control, /*isOwner=*/false);
        });
    }

    {
        auto cls = Rice::define_class_under<ui::Box, ui::Control>(m, "Box");
        cls.define_singleton_function("__create", &MakeControl<ui::Box>,
                                     "Create a Box. Attributes are applied as dui "
                                     "attributes.");
        BindBoxAddItem(cls);
        BindBoxRemoveItem(cls);
        BindBoxRemoveAllItems(cls);
        BindBoxOwnMethods(cls);
        // Layout is not a control, so its Box-side API is bound by hand.
        BindBoxLayoutApi(cls);

        RegisterControlType(typeid(ui::Box), [](ui::Control* control) -> Rice::Object {
            auto* box = dynamic_cast<ui::Box*>(control);
            if (box == nullptr)
            {
                return Rice::Object(Qnil);
            }
            return Rice::Data_Object<ui::Box>(box, /*isOwner=*/false);
        });
    }
}

} // namespace dui_ruby
