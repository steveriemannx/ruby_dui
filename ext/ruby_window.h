// The Ruby-subclassable window.
//
// A Ruby class deriving from Dui::WindowImplBase overrides the same virtuals a C++
// window would. Rice's Director locates the Ruby instance from the C++ pointer, so the
// trampoline does not have to store the wrapper -- the registry does that, for a
// different reason: keeping the wrapper alive while the window exists.
//
// Two overrides are deliberately unlike the rest:
//
//   OnInitWindow   Ruby runs first and the C++ base runs *unconditionally after*.
//                  WindowImplBase::OnInitWindow binds the caption buttons, which only
//                  exist once the control tree has been built -- so the Ruby body has
//                  to have run by then. "Ruby then C++" is not a fallback chain, and a
//                  raising Ruby override still counts as having run.
//
//   OnFinalMessage  Not overridable at all. ui::Window::OnFinalMessage is `delete
//                  this`, and the window's whole control tree is already gone by the
//                  time it runs, because FinalMessage() calls ClearWindow() first.
//                  Dispatching this one into Ruby would let a user subclass skip or
//                  duplicate the delete, and would hand them a window whose children
//                  are already destroyed. It only releases the registry's hold.

#ifndef DUI_RUBY_RUBY_WINDOW_H_
#define DUI_RUBY_RUBY_WINDOW_H_

#include "dui_ruby.h"

#include <dui/dui.h>

#include <string>

namespace dui_ruby
{

class RubyWindowImplBase : public ui::WindowImplBase, public Rice::Director
{
public:
    explicit RubyWindowImplBase(Rice::Object self);
    ~RubyWindowImplBase() override;

    // --- overridable from Ruby; the C++ base always runs --------------------
    std::string GetSkinFolder() override;
    std::string GetSkinFile() override;
    void OnInitWindow() override;
    void OnInitLayout() override;
    void OnPreCloseWindow() override;
    void OnCloseWindow() override;
    ui::Control* CreateControl(const std::string& strClass) override;

    // --- not overridable; see the header comment ---------------------------
    void OnFinalMessage() override;

private:
    /** Dispatch one virtual into Ruby if the user overrode it.
     *
     * Returns whether Ruby had an override -- not whether it succeeded. Callers chain
     * to the C++ base unconditionally, so a raising override must still count as
     * "handled"; otherwise the base would run twice for one call.
     */
    bool InvokeOverride(const char* ruby_name, int argc, const VALUE* argv,
                        Rice::Object* result);

    void InvokeVoidOverride(const char* ruby_name);
};

/** Wire a freshly constructed Ruby window wrapper into the runtime.
 *
 * Called from the Ruby-side initialize in lib/dui/window.rb: Rice's constructor
 * factory is not handed the wrapping object, so the binding cannot do this at
 * construction time. Also transfers ownership to C++, which deletes the window itself
 * in OnFinalMessage.
 */
void BindWindowToRegistry(Rice::Object self);

} // namespace dui_ruby

#endif // DUI_RUBY_RUBY_WINDOW_H_
