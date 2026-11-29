#include "dui_ruby.h"

#include <cstdint>
#include <string>
#include <unordered_map>

namespace dui_ruby
{

namespace
{

std::unordered_map<std::type_index, ControlWrapper> g_control_types;

int ApplyOneAttribute(VALUE key, VALUE value, VALUE argument)
{
    auto* control = reinterpret_cast<ui::Control*>(argument);

    VALUE name_value = Rice::detail::protect(rb_obj_as_string, key);
    std::string name = Rice::String(name_value).str();
    if (name == "class_")
    {
        // Ruby reserves `class`, so the facade accepts class_ as the spelling of the
        // XML attribute -- the same concession pydui makes for Python's keyword.
        name = "class";
    }

    // XML spells booleans "true"/"false"; Ruby's `true.to_s` is "true" as well, but
    // call it out rather than relying on that.
    std::string text;
    if (value == Qtrue)
    {
        text = "true";
    }
    else if (value == Qfalse)
    {
        text = "false";
    }
    else if (NIL_P(value))
    {
        text = "";
    }
    else
    {
        VALUE string_value = Rice::detail::protect(rb_obj_as_string, value);
        text = Rice::String(string_value).str();
    }

    control->SetAttribute(name, text);
    return ST_CONTINUE;
}

} // namespace

void RegisterControlType(const std::type_info& type, ControlWrapper wrapper)
{
    g_control_types.emplace(std::type_index(type), std::move(wrapper));
}

Rice::Object WrapControl(ui::Control* control)
{
    if (control == nullptr)
    {
        return Rice::Object(Qnil);
    }

    NoteIfTracked(control);

    auto found = g_control_types.find(std::type_index(typeid(*control)));
    if (found != g_control_types.end())
    {
        return found->second(control);
    }
    return Rice::Data_Object<ui::Control>(control, /*isOwner=*/false);
}

namespace
{

/** A Ruby-subclassed window has a wrapper whose Ruby class is the user's; handing back
 * the static type would lose every Ruby method the user defined. */
Rice::Object RegisteredWindowWrapper(ui::WindowImplBase* implementation)
{
    if (implementation == nullptr)
    {
        return Rice::Object(Qnil);
    }
    return GetWindow(implementation);
}

} // namespace

Rice::Object WrapWindow(ui::Window* window)
{
    if (window == nullptr)
    {
        return Rice::Object(Qnil);
    }

    Rice::Object wrapper = RegisteredWindowWrapper(dynamic_cast<ui::WindowImplBase*>(window));
    if (!wrapper.is_nil())
    {
        return wrapper;
    }

    NoteIfTracked(window);
    return Rice::Data_Object<ui::Window>(window, /*isOwner=*/false);
}

Rice::Object WrapWindow(ui::WindowImplBase* window)
{
    if (window == nullptr)
    {
        return Rice::Object(Qnil);
    }

    Rice::Object wrapper = RegisteredWindowWrapper(window);
    if (!wrapper.is_nil())
    {
        return wrapper;
    }

    NoteIfTracked(window);
    return Rice::Data_Object<ui::WindowImplBase>(window, /*isOwner=*/false);
}

Rice::Object WrapWindow(ui::WindowBase* window)
{
    if (window == nullptr)
    {
        return Rice::Object(Qnil);
    }

    Rice::Object wrapper = RegisteredWindowWrapper(dynamic_cast<ui::WindowImplBase*>(window));
    if (!wrapper.is_nil())
    {
        return wrapper;
    }

    NoteIfTracked(window);
    return Rice::Data_Object<ui::WindowBase>(window, /*isOwner=*/false);
}

Rice::Object WrapLayout(ui::Layout* layout)
{
    if (layout == nullptr)
    {
        return Rice::Object(Qnil);
    }
    NoteIfTracked(layout);
    return Rice::Data_Object<ui::Layout>(layout, /*isOwner=*/false);
}

ui::Window* ResolveWindow(Rice::Object parent)
{
    if (parent.is_nil())
    {
        throw Rice::Exception(rb_eTypeError, "parent must be a dui Window or Box");
    }

    // A Ruby window subclasses Rice's ui::WindowImplBase, which derives from Window,
    // so this accepts both plain windows and user subclasses.
    if (rb_obj_is_kind_of(parent.value(), Rice::Data_Type<ui::Window>::klass().value()))
    {
        return Rice::detail::From_Ruby<ui::Window*>().convert(parent.value());
    }
    if (rb_obj_is_kind_of(parent.value(), Rice::Data_Type<ui::Box>::klass().value()))
    {
        ui::Box* box = Rice::detail::From_Ruby<ui::Box*>().convert(parent.value());
        return box->GetWindow();
    }

    throw Rice::Exception(rb_eTypeError, "parent must be a dui Window or Box");
}

void ApplyAttributes(ui::Control* control, Rice::Object attributes)
{
    if (control == nullptr || attributes.is_nil())
    {
        return;
    }
    if (!RB_TYPE_P(attributes.value(), T_HASH))
    {
        throw Rice::Exception(rb_eTypeError, "attributes must be a Hash");
    }
    rb_hash_foreach(attributes.value(), ApplyOneAttribute,
                    reinterpret_cast<VALUE>(control));
}

} // namespace dui_ruby
