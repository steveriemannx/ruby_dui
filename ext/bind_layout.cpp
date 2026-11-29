// Bindings for the layout objects.
//
// A Layout is the thing a Box uses to arrange its children. In XML mode it is created
// for you from the container's attributes; in code mode the attributes still work, but
// these bindings are what let a container be given a different layout object outright.
//
// Ownership is dui's and it is mixed, which is the whole difficulty here:
//
//   * Box::Box(Window*, Layout*) takes over the layout it is given;
//   * Box::GetLayout() lends it back;
//   * Box::ResetLayout(Layout*) takes the new one and *hands back* the old one, which
//     the caller then has to release with Box::FreeLayout.
//
// So a layout is owned by whoever installed it last, and neither side can be given an
// owning wrapper. The wrappers are non-owning, and free_layout is bound so the handover
// can actually be completed from Ruby. See bind_box_layout.h for the container side.

#include "dui_ruby.h"
#include "bind_layout_freed.h"

#include <dui/dui.h>

#include <string>

namespace dui_ruby
{

void RequireLayoutLive(ui::Layout* layout)
{
    if (layout != nullptr && layout_guard::IsFreed(layout))
    {
        throw DeadObjectError();
    }
}

namespace
{

ui::Layout& LiveLayout(ui::Layout* layout)
{
    if (layout == nullptr)
    {
        throw Rice::Exception(rb_eTypeError, "layout must be a dui Layout");
    }
    if (layout_guard::IsFreed(layout))
    {
        throw DeadObjectError();
    }
    return *layout;
}

/** The API shared by every layout, including the concrete ones. */
template <class T>
void BindLayoutApi(Rice::Data_Type<T>& cls)
{
    cls.define_method("layout_type", [](T& self) -> ui::LayoutType {
        return LiveLayout(&self).GetLayoutType();
    }, "Which arrangement this is.");

    // The same attribute vocabulary the XML container uses, so a layout can be
    // configured the way a control is: child_margin, child_halign, ...
    //
    // Layout::SetAttribute takes a DpiManager, which is not something Ruby holds -- it
    // is taken from the window the layout is installed in. A layout with no owner has
    // no window and therefore no DPI to scale against, so the call fails rather than
    // guessing.
    cls.define_method("set_attribute", [](T& self, const std::string& name,
                                          const std::string& value) -> bool {
        ui::Layout& layout = LiveLayout(&self);
        ui::Box* owner = layout.GetOwner();
        ui::Window* window = owner != nullptr ? owner->GetWindow() : nullptr;
        if (window == nullptr)
        {
            throw Rice::Exception(
                rb_eRuntimeError,
                "dui: set_attribute needs the layout to be installed in a container "
                "first -- the DPI it scales against comes from the window");
        }
        return layout.SetAttribute(name, value, window->Dpi());
    }, Rice::Arg("name"), Rice::Arg("value"));

    cls.define_method("is_v_layout", [](T& self) -> bool {
        return LiveLayout(&self).IsVLayout();
    });
    cls.define_method("is_h_layout", [](T& self) -> bool {
        return LiveLayout(&self).IsHLayout();
    });
    cls.define_method("is_tile_layout", [](T& self) -> bool {
        return LiveLayout(&self).IsTileLayout();
    });

    cls.define_method("get_owner", [](T& self) -> Rice::Object {
        return WrapControl(LiveLayout(&self).GetOwner());
    }, "The Box this layout is installed in, or nil.");

    cls.define_method("set_child_margin", [](T& self, int margin) {
        LiveLayout(&self).SetChildMargin(margin);
    }, Rice::Arg("margin"));
    cls.define_method("set_child_margin_x", [](T& self, int margin) {
        LiveLayout(&self).SetChildMarginX(margin);
    }, Rice::Arg("margin"));
    cls.define_method("set_child_margin_y", [](T& self, int margin) {
        LiveLayout(&self).SetChildMarginY(margin);
    }, Rice::Arg("margin"));
    cls.define_method("get_child_margin_x", [](T& self) -> int32_t {
        return LiveLayout(&self).GetChildMarginX();
    });
    cls.define_method("get_child_margin_y", [](T& self) -> int32_t {
        return LiveLayout(&self).GetChildMarginY();
    });

    cls.define_method("set_child_halign", [](T& self, ui::HorAlignType align) {
        LiveLayout(&self).SetChildHAlignType(align);
    }, Rice::Arg("align"));
    cls.define_method("set_child_valign", [](T& self, ui::VerAlignType align) {
        LiveLayout(&self).SetChildVAlignType(align);
    }, Rice::Arg("align"));
}

/** Bind one concrete layout as a subclass of the base.
 *
 * A layout is never wrapped as owned by Ruby. Ownership is dui's and it is mixed -- a
 * Box takes over the layout it is given, and ResetLayout hands the previous one back --
 * so there is no single correct moment for Ruby to delete one. The wrappers are
 * therefore non-owning, and free_layout is the one release path Ruby can perform
 * itself; a layout never installed is a small leak, which is what pydui chose too.
 */
template <class T>
void BindLayoutType(Rice::Module& m, const char* name, const char* description)
{
    auto cls = Rice::define_class_under<T, ui::Layout>(m, name);
    cls.define_singleton_function("new", []() -> Rice::Object {
        return Rice::Data_Object<T>(new T(), /*isOwner=*/false);
    }, "Create a detached layout. Install it with Box#reset_layout.");
    BindLayoutApi(cls);
    cls.define_method("to_s", [name](T&) -> std::string {
        return std::string("<dui.") + name + ">";
    });
}

} // namespace

void BindLayout(Rice::Module& m)
{
    {
        auto cls = Rice::define_class_under<ui::Layout>(m, "Layout");
        cls.define_singleton_function("new", []() -> Rice::Object {
            return Rice::Data_Object<ui::Layout>(new ui::Layout(), /*isOwner=*/false);
        }, "Create a detached layout. Install it with Box#reset_layout.");
        BindLayoutApi(cls);
    }

    BindLayoutType<ui::VLayout>(m, "VLayout", "Stacks children vertically.");
    BindLayoutType<ui::HLayout>(m, "HLayout", "Places children side by side.");
    BindLayoutType<ui::VFlowLayout>(m, "VFlowLayout",
                                    "Wraps children onto new rows as they fill.");
    BindLayoutType<ui::HFlowLayout>(m, "HFlowLayout",
                                    "Wraps children onto new columns as they fill.");
    BindLayoutType<ui::VTileLayout>(m, "VTileLayout", "Lays children out in a grid.");
    BindLayoutType<ui::HTileLayout>(m, "HTileLayout", "Lays children out in a grid.");
    BindLayoutType<ui::GridLayout>(m, "GridLayout",
                                   "Arranges children on an explicit row/column grid.");
}

} // namespace dui_ruby
