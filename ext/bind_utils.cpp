// Bindings for dui's standalone utility types: paths, the clipboard, the system
// dialogs, and the tray icon.
//
// Unlike the controls, none of these belongs to a window or is owned by the framework.
// They are either value-like (FilePath), stateless (Clipboard, SystemUtil -- both of
// which are just namespaces full of statics), or owned by Ruby outright (TrayIcon,
// which dui hands back as a unique_ptr). So none of them needs the liveness guard the
// controls use, and TrayIcon gets an ordinary owning wrapper.

#include "dui_ruby.h"

#include <dui/dui.h>

#include <cstdint>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace dui_ruby
{

namespace
{

/** `(label, pattern)` pairs as FileDialog's filter list.
 *
 * The C++ side wants a vector of FileType; from Ruby a list of pairs is the shape that
 * does not make the caller build a struct by hand.
 */
std::vector<ui::FileDialog::FileType> ToFileTypes(Rice::Object types)
{
    std::vector<ui::FileDialog::FileType> result;
    if (types.is_nil())
    {
        return result;
    }
    if (!RB_TYPE_P(types.value(), T_ARRAY))
    {
        throw Rice::Exception(rb_eTypeError,
                              "file_types must be a list of (label, pattern) pairs");
    }

    const long length = RARRAY_LEN(types.value());
    for (long index = 0; index < length; ++index)
    {
        const VALUE item = rb_ary_entry(types.value(), index);
        if (!RB_TYPE_P(item, T_ARRAY) || RARRAY_LEN(item) != 2)
        {
            throw Rice::Exception(rb_eArgError,
                                  "each file type must be a (label, pattern) pair");
        }
        std::string name =
            Rice::detail::From_Ruby<std::string>().convert(rb_ary_entry(item, 0));
        std::string pattern =
            Rice::detail::From_Ruby<std::string>().convert(rb_ary_entry(item, 1));
        result.push_back({name, pattern});
    }
    return result;
}

/** The parent window argument, which every dialog accepts as nil. */
ui::Window* OptionalWindow(Rice::Object parent)
{
    if (parent.is_nil())
    {
        return nullptr;
    }
    return ResolveWindow(parent);
}

/** Call a Ruby callable from C++ with three arguments.
 *
 * The tray icon's message callback arrives from the message loop, where run() released
 * the GVL, so the VALUES it is called with have to be built *after* the GVL is
 * re-acquired -- not passed in as pre-built objects.
 */
void InvokeRubyWithThree(Rice::Object callable, VALUE first, VALUE second, VALUE third)
{
    struct Call
    {
        VALUE receiver;
        ID method;
        VALUE arguments[3];
        VALUE result;
    } call{callable.value(), rb_intern("call"), {first, second, third}, Qnil};

    auto invoke = [](VALUE data) -> VALUE {
        auto* call = reinterpret_cast<Call*>(data);
        call->result = rb_funcallv(call->receiver, call->method, 3, call->arguments);
        return call->result;
    };

    int state = 0;
    rb_protect(invoke, reinterpret_cast<VALUE>(&call), &state);
    if (state != 0)
    {
        ReportRubyException();
    }
}

} // namespace

void BindUtils(Rice::Module& m)
{
    // ---- FilePath --------------------------------------------------------
    //
    // The two-argument constructor dui uses to skip lexical normalisation is left out:
    // from Ruby it would be a second overload of the same string, and the default
    // behaviour is the one callers want.
    {
        auto cls = Rice::define_class_under<ui::FilePath>(m, "FilePath");
        cls.define_constructor(Rice::Constructor<ui::FilePath>());
        cls.define_constructor(Rice::Constructor<ui::FilePath, std::string>(),
                               Rice::Arg("path"));
        cls.define_method("is_empty", [](ui::FilePath& self) -> bool {
            return self.IsEmpty();
        });
        cls.define_method("is_relative_path", [](ui::FilePath& self) -> bool {
            return self.IsRelativePath();
        });
        cls.define_method("is_absolute_path", [](ui::FilePath& self) -> bool {
            return self.IsAbsolutePath();
        });
        cls.define_method("exists", [](ui::FilePath& self) -> bool {
            return self.IsExistsPath();
        });
        cls.define_method("is_file", [](ui::FilePath& self) -> bool {
            return self.IsExistsFile();
        });
        cls.define_method("is_directory", [](ui::FilePath& self) -> bool {
            return self.IsExistsDirectory();
        });
        cls.define_method("to_string", [](ui::FilePath& self) -> std::string {
            return self.ToString();
        });
        cls.define_method("to_s", [](ui::FilePath& self) -> std::string {
            return self.ToString();
        });
        cls.define_method("inspect", [](ui::FilePath& self) -> std::string {
            return "<dui.FilePath '" + self.ToString() + "'>";
        });
        cls.define_method("file_name", [](ui::FilePath& self) -> std::string {
            return self.GetFileName();
        });
        cls.define_method("file_extension", [](ui::FilePath& self) -> std::string {
            return self.GetFileExtension();
        });
        cls.define_method("parent_path", [](ui::FilePath& self) -> std::string {
            return self.GetParentPath().ToString();
        });
        cls.define_method("==", [](ui::FilePath& a, ui::FilePath& b) -> bool {
            return a.ToString() == b.ToString();
        });
    }

    // ---- Clipboard -------------------------------------------------------
    //
    // Two free functions rather than a class: dui's Clipboard is nothing but statics,
    // and a Ruby class holding only class methods is a namespace with extra steps.
    m.define_singleton_function("clipboard_get_text", []() -> Rice::Object {
        std::string text;
        if (!ui::Clipboard::GetClipboardText(text))
        {
            return Rice::Object(Qnil); // the clipboard holds something that is not text
        }
        return Rice::Object(rb_utf8_str_new(text.data(), static_cast<long>(text.size())));
    });

    m.define_singleton_function("clipboard_set_text", [](const std::string& text) -> bool {
        return ui::Clipboard::SetClipboardText(text);
    }, Rice::Arg("text"));

    // ---- SystemUtil ------------------------------------------------------
    m.define_singleton_function("open_url", [](const std::string& url) -> bool {
        return ui::SystemUtil::OpenUrl(url);
    }, Rice::Arg("url"), "Open a URL with the system's default handler.");

    m.define_singleton_function("show_message_box", [](Rice::Object parent,
                                                       const std::string& content,
                                                       const std::string& title) {
        // Modal, and it runs a nested loop -- so it must be on the UI thread, which
        // RequireUIThread reports clearly rather than leaving a hang to diagnose.
        RequireUIThread();
        ui::SystemUtil::ShowMessageBox(OptionalWindow(parent), content, title);
    }, Rice::Arg("content"), Rice::Arg("title"), Rice::Arg("parent") = Rice::Object(Qnil),
       "Show a modal message box. Blocks until dismissed.");

    // ---- FileDialog ------------------------------------------------------
    //
    // The Browse* methods all report through out-parameters; Ruby has no such thing, so
    // each becomes a free function that returns the path or nil. The file type filter
    // becomes a list of (label, pattern) pairs rather than a struct to construct.
    {
        auto cls = Rice::define_class_under<ui::FileDialog::FileType>(
            m, "FileDialogFileType");
        cls.define_constructor(
            Rice::Constructor<ui::FileDialog::FileType, std::string, std::string>(),
            Rice::Arg("name"), Rice::Arg("extension"));
        cls.define_method("name", [](ui::FileDialog::FileType& self) -> std::string {
            return self.szName;
        });
        cls.define_method("name=", [](ui::FileDialog::FileType& self,
                                      const std::string& name) {
            self.szName = name;
        }, Rice::Arg("name"));
        cls.define_method("extension", [](ui::FileDialog::FileType& self) -> std::string {
            return self.szExt;
        });
        cls.define_method("extension=", [](ui::FileDialog::FileType& self,
                                          const std::string& extension) {
            self.szExt = extension;
        }, Rice::Arg("extension"));
        cls.define_method("inspect", [](ui::FileDialog::FileType& self) -> std::string {
            return "<dui.FileDialogFileType '" + self.szName + "' '" + self.szExt + "'>";
        });
    }

    m.define_singleton_function(
        "open_file",
        [](Rice::Object window, Rice::Object file_types, const std::string& default_ext,
           const std::string& file_name, const std::string& start_dir) -> Rice::Object {
            RequireUIThread();
            ui::FileDialog dialog;
            ui::FilePath path;
            if (!dialog.BrowseForFile(OptionalWindow(window), path, true,
                                      ToFileTypes(file_types), -1, default_ext,
                                      file_name, ui::FilePath(start_dir)))
            {
                return Rice::Object(Qnil); // cancelled
            }
            const std::string text = path.ToString();
            return Rice::Object(rb_utf8_str_new(text.data(),
                                                static_cast<long>(text.size())));
        },
        Rice::Arg("window"), Rice::Arg("file_types") = Rice::Object(Qnil),
        Rice::Arg("default_ext") = std::string(""),
        Rice::Arg("file_name") = std::string(""),
        Rice::Arg("start_dir") = std::string(""),
        "Ask for a file to open. Returns the path, or nil if cancelled.");

    m.define_singleton_function(
        "save_file",
        [](Rice::Object window, Rice::Object file_types, const std::string& default_ext,
           const std::string& file_name, const std::string& start_dir) -> Rice::Object {
            RequireUIThread();
            ui::FileDialog dialog;
            ui::FilePath path;
            if (!dialog.BrowseForFile(OptionalWindow(window), path, false,
                                      ToFileTypes(file_types), -1, default_ext,
                                      file_name, ui::FilePath(start_dir)))
            {
                return Rice::Object(Qnil);
            }
            const std::string text = path.ToString();
            return Rice::Object(rb_utf8_str_new(text.data(),
                                                static_cast<long>(text.size())));
        },
        Rice::Arg("window"), Rice::Arg("file_types") = Rice::Object(Qnil),
        Rice::Arg("default_ext") = std::string(""),
        Rice::Arg("file_name") = std::string(""),
        Rice::Arg("start_dir") = std::string(""),
        "Ask for a file to save to. Returns the path, or nil if cancelled.");

    m.define_singleton_function(
        "open_files",
        [](Rice::Object window, Rice::Object file_types, const std::string& default_ext,
           const std::string& start_dir) -> Rice::Object {
            RequireUIThread();
            ui::FileDialog dialog;
            std::vector<ui::FilePath> paths;
            if (!dialog.BrowseForFiles(OptionalWindow(window), paths,
                                       ToFileTypes(file_types), -1, default_ext,
                                       ui::FilePath(start_dir)))
            {
                return Rice::Object(Qnil);
            }
            Rice::Array result;
            for (const auto& path : paths)
            {
                const std::string text = path.ToString();
                result.push(Rice::Object(rb_utf8_str_new(
                    text.data(), static_cast<long>(text.size()))));
            }
            return result;
        },
        Rice::Arg("window"), Rice::Arg("file_types") = Rice::Object(Qnil),
        Rice::Arg("default_ext") = std::string(""),
        Rice::Arg("start_dir") = std::string(""),
        "Ask for several files. Returns a list of paths, or nil if cancelled.");

    m.define_singleton_function(
        "browse_folder",
        [](Rice::Object window, const std::string& start_dir) -> Rice::Object {
            RequireUIThread();
            ui::FileDialog dialog;
            ui::FilePath path;
            if (!dialog.BrowseForFolder(OptionalWindow(window), path,
                                        ui::FilePath(start_dir)))
            {
                return Rice::Object(Qnil);
            }
            const std::string text = path.ToString();
            return Rice::Object(rb_utf8_str_new(text.data(),
                                                static_cast<long>(text.size())));
        },
        Rice::Arg("window"), Rice::Arg("start_dir") = std::string(""),
        "Ask for a folder. Returns the path, or nil if cancelled.");

    m.define_singleton_function(
        "browse_folders",
        [](Rice::Object window, const std::string& start_dir) -> Rice::Object {
            RequireUIThread();
            ui::FileDialog dialog;
            std::vector<ui::FilePath> paths;
            if (!dialog.BrowseForFolders(OptionalWindow(window), paths,
                                         ui::FilePath(start_dir)))
            {
                return Rice::Object(Qnil);
            }
            Rice::Array result;
            for (const auto& path : paths)
            {
                const std::string text = path.ToString();
                result.push(Rice::Object(rb_utf8_str_new(
                    text.data(), static_cast<long>(text.size()))));
            }
            return result;
        },
        Rice::Arg("window"), Rice::Arg("start_dir") = std::string(""),
        "Ask for several folders. Returns a list of paths, or nil if cancelled.");

    // ---- TrayIcon --------------------------------------------------------
    Rice::define_enum_under<ui::TrayIconMessageType>("TrayIconMessageType", m)
        .define_value("LeftClick", ui::TrayIconMessageType::kLeftClick)
        .define_value("LeftDoubleClick", ui::TrayIconMessageType::kLeftDoubleClick)
        .define_value("RightClick", ui::TrayIconMessageType::kRightClick)
        .define_value("RightDoubleClick", ui::TrayIconMessageType::kRightDoubleClick)
        .define_value("MiddleClick", ui::TrayIconMessageType::kMiddleClick)
        .define_value("MouseMove", ui::TrayIconMessageType::kMouseMove)
        .define_value("ShowBalloon", ui::TrayIconMessageType::kShowBalloon);

    {
        // An owning wrapper, unusually for this project: dui creates tray icons as
        // unique_ptr and never destroys them itself, so Ruby is the owner here.
        auto cls = Rice::define_class_under<ui::TrayIcon>(m, "TrayIcon");
        cls.define_singleton_function(
            "create",
            [](Rice::Object window, const std::string& icon_path,
               const std::string& tooltip) -> Rice::Object {
                // dui takes the owning window; without one the tray icon has nothing
                // to route its messages through.
                ui::Window* owner = ResolveWindow(window);
                auto icon = ui::TrayIcon::Create(owner, icon_path, tooltip);
                if (!icon)
                {
                    throw std::runtime_error("dui: could not create the tray icon");
                }
                return Rice::Data_Object<ui::TrayIcon>(icon.release(), /*isOwner=*/true);
            },
            Rice::Arg("window"), Rice::Arg("icon_path"),
            Rice::Arg("tooltip") = std::string(""),
            "Create and show a tray icon. Ruby owns the result.");

        cls.define_method("set_icon", [](ui::TrayIcon& self, Rice::Object window,
                                         const std::string& icon_path) -> bool {
            return self.SetIcon(ResolveWindow(window), icon_path);
        }, Rice::Arg("window"), Rice::Arg("icon_path"));

        cls.define_method("set_tooltip", [](ui::TrayIcon& self,
                                            const std::string& tooltip) {
            self.SetTooltip(tooltip);
        }, Rice::Arg("tooltip"));
        cls.define_method("show_balloon", [](ui::TrayIcon& self,
                                             const std::string& title,
                                             const std::string& content,
                                             int timeout_ms) {
            self.ShowBalloon(title, content, timeout_ms);
        }, Rice::Arg("title"), Rice::Arg("content"), Rice::Arg("timeout_ms") = 3000);
        cls.define_method("hide", [](ui::TrayIcon& self) { self.Hide(); });
        cls.define_method("show", [](ui::TrayIcon& self) { self.Show(); });
        cls.define_method("is_visible", [](ui::TrayIcon& self) -> bool {
            return self.IsTrayVisible();
        });
        cls.define_method("remove", [](ui::TrayIcon& self) { self.Remove(); });

        // Same shape as the event bridge: the lambda captures an integer, and the Ruby
        // callable lives in the registry, so no VALUE is ever released on a thread
        // without the GVL.
        cls.define_method("set_message_callback", [](ui::TrayIcon& self,
                                                     Rice::Object callable) {
            const std::uint64_t id = AddCallback(callable, nullptr);
            self.SetMessageCallback([id](ui::TrayIconMessageType type, int32_t x,
                                         int32_t y) {
                RunWithGvl([id, type, x, y]() {
                    Rice::Object handler = GetCallback(id);
                    if (handler.is_nil())
                    {
                        return;
                    }
                    InvokeRubyWithThree(
                        handler,
                        Rice::Object(Rice::detail::to_ruby(type)).value(),
                        Rice::Object(Rice::detail::to_ruby(x)).value(),
                        Rice::Object(Rice::detail::to_ruby(y)).value());
                });
            });
        }, Rice::Arg("callable"),
           "Call callable(message_type, x, y) on a tray icon event.");
    }
}

} // namespace dui_ruby
