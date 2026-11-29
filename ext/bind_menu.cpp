// Bindings for the popup menu.
//
// Menu and MenuItem are not in dui's control factory, so the generator never sees
// them -- Menu is a window rather than a control (it derives from WindowImplBase) and
// MenuItem is constructed against a menu rather than against a window's control tree.
// The C++ examples build their settings menus out of exactly these two, so binding them
// here is what makes the equivalent possible from Ruby.
//
// Registration order matters: MenuItem derives from ListBoxItem, which the generated
// chunks register, and Menu derives from WindowImplBase, which bind_window registers.
// module.cpp calls this after both.

#include "dui_ruby.h"
#include "api_binders.h"

#include <dui/dui.h>

#include <string>

namespace dui_ruby
{

void BindMenu(Rice::Module& m)
{
    // ---- MenuItem --------------------------------------------------------
    //
    // A list-box item by descent, so it inherits the control API -- including the text
    // one, which the LabelOwner base adds.
    {
        auto cls = Rice::define_class_under<ui::MenuItem, ui::ListBoxItem>(m, "MenuItem");
        cls.define_singleton_function("__create", &MakeControl<ui::MenuItem>);
        BindLabelOwnerApi(cls);
        RegisterControlType(typeid(ui::MenuItem), [](ui::Control* control) -> Rice::Object {
            auto* item = dynamic_cast<ui::MenuItem*>(control);
            if (item == nullptr)
            {
                return Rice::Object(Qnil);
            }
            return Rice::Data_Object<ui::MenuItem>(item, /*isOwner=*/false);
        });

        cls.define_method("add_sub_menu_item", [](ui::MenuItem& self,
                                                  Rice::Object item) -> bool {
            RequireLive(&self);
            // The parent menu takes over the sub-item's ownership.
            return self.AddSubMenuItem(ToControl<ui::MenuItem>(item));
        }, Rice::Arg("item"),
           "Nest another item under this one. The menu takes ownership of it.");

        cls.define_method("add_sub_menu_item_at", [](ui::MenuItem& self,
                                                     Rice::Object item,
                                                     int index) -> bool {
            RequireLive(&self);
            return self.AddSubMenuItemAt(ToControl<ui::MenuItem>(item),
                                         static_cast<size_t>(index));
        }, Rice::Arg("item"), Rice::Arg("index"));

        cls.define_method("remove_sub_menu_item", [](ui::MenuItem& self,
                                                     Rice::Object item) -> bool {
            RequireLive(&self);
            return self.RemoveSubMenuItem(ToControl<ui::MenuItem>(item));
        }, Rice::Arg("item"));

        cls.define_method("remove_all_sub_menu_items", [](ui::MenuItem& self) {
            RequireLive(&self);
            self.RemoveAllSubMenuItem();
        });
    }

    // ---- Menu ------------------------------------------------------------
    {
        auto cls = Rice::define_class_under<ui::Menu, ui::WindowImplBase>(m, "Menu");
        cls.define_singleton_function(
            "new",
            [](Rice::Object parent, Rice::Object related) -> Rice::Object {
                // The parent window is required: without it the application's own
                // window stops receiving events while the menu is up.
                ui::Window* window = ResolveWindow(parent);
                ui::Control* related_control =
                    related.is_nil() ? nullptr : ToControl<ui::Control>(related);
                auto* menu = new ui::Menu(window, related_control);
                // Recorded while it is certainly alive, like every other object the
                // bindings hand out. dui deletes the menu itself when it closes.
                NoteIfTracked(menu);
                return Rice::Data_Object<ui::Menu>(menu, /*isOwner=*/false);
            },
            Rice::Arg("parent"), Rice::Arg("related") = Rice::Object(Qnil),
            "Create a popup menu. `related` is the control it drops down from, whose "
            "state is shown as pushed while the menu is open.");

        cls.define_method("show_menu", [](ui::Menu& self, const std::string& xml, int x,
                                          int y) {
            RequireLive(&self);
            self.ShowMenu(xml, ui::UiPoint(x, y));
        }, Rice::Arg("xml"), Rice::Arg("x"), Rice::Arg("y"),
           "Show the menu, laid out from an XML template beneath the resource root.");

        cls.define_method("set_skin_folder", [](ui::Menu& self,
                                                const std::string& folder) {
            RequireLive(&self);
            self.SetSkinFolder(folder);
        }, Rice::Arg("folder"),
           "Where the menu's resources are looked up. Defaults to 'menu'.");

        cls.define_method("set_sub_menu_xml", [](ui::Menu& self,
                                                 const std::string& submenu_xml,
                                                 const std::string& submenu_node_name) {
            RequireLive(&self);
            self.SetSubMenuXml(submenu_xml, submenu_node_name);
        }, Rice::Arg("submenu_xml"), Rice::Arg("submenu_node_name"));

        cls.define_method("add_menu_item", [](ui::Menu& self,
                                              Rice::Object item) -> bool {
            RequireLive(&self);
            return self.AddMenuItem(ToControl<ui::MenuItem>(item));
        }, Rice::Arg("item"), "Append a top-level item. The menu owns it.");

        cls.define_method("remove_menu_item", [](ui::Menu& self,
                                                 Rice::Object item) -> bool {
            RequireLive(&self);
            return self.RemoveMenuItem(ToControl<ui::MenuItem>(item));
        }, Rice::Arg("item"));

        cls.define_method("add_menu_control", [](ui::Menu& self,
                                                 Rice::Object control) -> bool {
            RequireLive(&self);
            // For things that are not items -- a separator, most often.
            return self.AddMenuControl(ToControl<ui::Control>(control));
        }, Rice::Arg("control"));

        cls.define_method("close_menu", [](ui::Menu& self) {
            RequireLive(&self);
            self.CloseMenu();
        });
    }
}

} // namespace dui_ruby
