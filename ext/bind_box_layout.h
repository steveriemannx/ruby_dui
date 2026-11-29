// The layout API for a container, as a template so it can be added to a Box that has
// already been registered elsewhere.
//
// The ownership rules are dui's and mixed:
//
//   * Box::Box(Window*, Layout*) takes over the layout it is given;
//   * Box::GetLayout() lends it back;
//   * Box::ResetLayout(Layout*) takes the new one and *hands back* the old one, which
//     the caller then has to release with Box::FreeLayout.
//
// So a layout is owned by whoever installed it last, and neither side can be given an
// owning wrapper. The wrappers are non-owning, and free_layout is bound so the handover
// can actually be completed from Ruby.

#ifndef DUI_RUBY_BIND_BOX_LAYOUT_H_
#define DUI_RUBY_BIND_BOX_LAYOUT_H_

#include "dui_ruby.h"
#include "bind_layout_freed.h"

#include <dui/dui.h>

namespace dui_ruby
{

template <class T>
void BindBoxLayoutApi(Rice::Data_Type<T>& cls)
{
    cls.define_method("get_layout", [](T& self) -> Rice::Object {
        RequireLive(&self);
        ui::Layout* layout = self.GetLayout();
        if (layout == nullptr)
        {
            return Rice::Object(Qnil);
        }
        return WrapLayout(layout);
    }, "The layout this container is using. The container owns it.");

    cls.define_method("reset_layout", [](T& self, Rice::Object layout) -> Rice::Object {
        RequireLive(&self);
        // nil means "no layout object", which dui accepts; anything else has to be a
        // live layout.
        ui::Layout* replacement = layout.is_nil() ? nullptr : ToLayout(layout);
        // The container takes over the new layout and hands back the old one. The
        // returned layout is now the caller's to release with free_layout.
        ui::Layout* previous = self.ResetLayout(replacement);
        if (previous == nullptr)
        {
            return Rice::Object(Qnil);
        }
        return WrapLayout(previous);
    }, Rice::Arg("layout"),
       "Install a layout. Returns the previous one, which the container no longer "
       "owns -- release it with free_layout, or let it leak.");

    cls.define_method("free_layout", [](T& self, Rice::Object layout_object) {
        RequireLive(&self);
        if (layout_object.is_nil())
        {
            return;
        }
        ui::Layout* layout = ToLayout(layout_object);
        self.FreeLayout(layout);
        // Recorded so a wrapper still pointing at it raises rather than reaching into
        // freed memory. This is the one release Ruby can perform itself; a layout freed
        // because its container was destroyed cannot be seen.
        layout_guard::MarkFreed(layout);
    }, Rice::Arg("layout"));
}

} // namespace dui_ruby

#endif // DUI_RUBY_BIND_BOX_LAYOUT_H_
