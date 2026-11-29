// Bindings for the managers hanging off GlobalManager.
//
// GlobalManager is where dui keeps its process-wide state, and its accessors are the
// entry points into it. Each of these is a small set of genuinely user-facing calls:
//
//   ColorManager  read and register named colours (the ones bkcolor="..." refers to)
//   LangManager   load a string table and look strings up in it
//   WindowManager enumerate the open windows
//   FontManager   ask whether a font id exists
//   DpiManager    ask about DPI awareness
//
// The ones left out are left out for cause: GetRenderFactory is the renderer, which
// Ruby does not drive; ImageManager's cache is already covered by decode_image; Icon,
// Cursor and MemoryResources have no call a Ruby caller would make -- the icon and
// cursor names are used as attribute strings, and resources are handled at startup.
//
// Names are free functions rather than manager objects: dui's managers are statics
// reached through a singleton, and handing Ruby a ColorManager would only add a step
// between the caller and the one thing they wanted to do.

#include "dui_ruby.h"

#include <dui/dui.h>

#include <dui/Core/ColorManager.h>
#include <dui/Core/DpiAwareness.h>
#include <dui/Core/DpiManager.h>
#include <dui/Core/FontManager.h>
#include <dui/Core/IconManager.h>
#include <dui/Core/LangManager.h>
#include <dui/Core/WindowManager.h>

#include <string>
#include <vector>

namespace dui_ruby
{

namespace
{

/** GlobalManager, or a clear error rather than a crash before startup(). */
ui::GlobalManager& Manager()
{
    return ui::GlobalManager::Instance();
}

} // namespace

void BindManagers(Rice::Module& m)
{
    // ---- colours ---------------------------------------------------------
    m.define_singleton_function("color", [](const std::string& name) -> ui::UiColor {
        return Manager().Color().GetColor(name);
    }, Rice::Arg("name"),
       "Look up a named colour, e.g. 'bk_wnd_darkcolor'. Returns a UiColor; an unknown "
       "name gives an empty one.");

    m.define_singleton_function("add_color", [](const std::string& name,
                                                Rice::Object value) {
        // Accepting a UiColor or the same strings an attribute takes -- '#FF6B35',
        // 'blue' -- so a colour read from the theme can be registered back under
        // another name without converting by hand.
        if (rb_obj_is_kind_of(value.value(),
                              Rice::Data_Type<ui::UiColor>::klass().value()))
        {
            Manager().Color().AddColor(
                name, Rice::detail::From_Ruby<ui::UiColor>().convert(value.value()));
            return;
        }
        Manager().Color().AddColor(
            name, Rice::detail::From_Ruby<std::string>().convert(value.value()));
    }, Rice::Arg("name"), Rice::Arg("value"),
       "Register a colour name, so attributes can refer to it afterwards. The value is "
       "either a UiColor or a string such as '#FF6B35'.");

    m.define_singleton_function("parse_color", [](const std::string& text) -> ui::UiColor {
        return ui::ColorManager::ConvertToUiColor(text);
    }, Rice::Arg("text"),
       "Parse a colour the way an attribute would: '#AARRGGBB', or a built-in name such "
       "as 'blue'.");

    // ---- language --------------------------------------------------------
    //
    // ReloadLanguage takes the directory and the file name as two arguments rather than
    // one path, because in the embedded-resources mode there is no path to join. The
    // directory is left empty on purpose: an empty path means "reuse the one already
    // established", which startup() set from the resource root.
    m.define_singleton_function("load_language", [](const std::string& file_name) -> bool {
        return Manager().ReloadLanguage(ui::FilePath(), file_name);
    }, Rice::Arg("file_name"),
       "Switch to another language table, e.g. 'en_US.txt'. startup() already loads "
       "'zh_CN.txt'. A failed load leaves the table empty, so check the result.");

    m.define_singleton_function("translate", [](const std::string& id) -> std::string {
        return Manager().Lang().GetStringViaID(id);
    }, Rice::Arg("id"),
       "The string registered under this id, or an empty string if there is none. Does "
       "not fall back to the id itself, so check the result.");

    // ---- windows ---------------------------------------------------------
    m.define_singleton_function("windows", []() -> Rice::Array {
        Rice::Array result;
        for (const auto& window : Manager().Windows().GetAllWindowList())
        {
            // get(), not the pointer itself: WindowPtr is dui's own ControlPtrT, which
            // Rice has no caster for. Borrowed either way; the framework owns windows.
            ui::Window* raw = window.get();
            result.push(raw == nullptr ? Rice::Object(Qnil) : WrapWindow(raw));
        }
        return result;
    }, "Every open window, as a list. The framework owns them.");

    // ---- fonts -----------------------------------------------------------
    m.define_singleton_function("has_font", [](const std::string& font_id) -> bool {
        return Manager().Font().HasFontId(font_id);
    }, Rice::Arg("font_id"),
       "Whether a font id exists, e.g. 'system_12'. These are the names the theme and "
       "the font attribute use.");

    // ---- icons -----------------------------------------------------------
    m.define_singleton_function("add_icon", [](const std::string& image_string) -> int32_t {
        return Manager().Icon().AddIcon(image_string);
    }, Rice::Arg("image_string"),
       "Register a themed image string (e.g. 'public/filesystem/folder.svg') as an icon "
       "and return its id, for TreeNode#set_bk_icon_id.");

    // ---- DPI -------------------------------------------------------------
    m.define_singleton_function("is_dpi_aware", []() -> bool {
        return Manager().Dpi().IsDpiAware();
    }, "Whether the process took over DPI handling.");

    m.define_singleton_function("dpi_awareness", []() -> ui::DpiAwarenessMode {
        return Manager().Dpi().GetDpiAwareness();
    }, "Which DPI awareness mode is in effect.");
}

} // namespace dui_ruby
