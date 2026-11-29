# ruby_dui — Ruby bindings for dui

[dui](https://github.com/rhett-lee/dui) is a cross-platform C++ UI library rendered
with Skia. dui has three ways to describe a UI — XML, XML compiled to C++ at build
time, and plain C++. These bindings expose the third: build the control tree from
Ruby, and attach Ruby callables as event handlers. XML mode works too, because it
rides along on the same window machinery.

This is the Ruby sibling of [pydui](https://github.com/rhett-lee/dui), the Python
bindings for the same library: same architecture, same generated control table, same
choices about liveness and the GVL. The whole toolchain here is Ruby -- the binding
generator and the dui header parsers are Ruby programs, with no Python at build,
test or generation time.

```ruby
require "dui"

class MainForm < Dui::WindowImplBase
  def on_init_window
    set_window_size(800, 600)
    root = Dui::VBox.new(self, bkcolor: "bk_wnd_darkcolor")
    @label = Dui::Label.new(self, name: "hello_label", text: "Hello, dui!")
    button = Dui::Button.new(self, name: "hello_btn", text: "Click Me")
    root.add_item(@label)
    root.add_item(button)
    button.attach_click do |_args|
      @label.set_text("Hello from Ruby!")
      true
    end
    attach_box(root)
  end
end

Dui.run_window(MainForm, title: "Hello")
```

`run_window` is the whole application in one call — it mirrors dui's own
`ui::RunWindow`, which exists for the same reason. It also takes a plain callable
instead of a class, for windows with no state:

```ruby
def build(window)
  root = Dui::VBox.new(window)
  label = Dui::Label.new(window, text: "Hello, dui!")
  button = Dui::Button.new(window, text: "Click Me")
  button.attach_click { |_args| label.set_text("clicked"); true }
  root.add_item(label)
  root.add_item(button)
  window.attach_box(root)
end

Dui.run_window(method(:build), title: "Hello")
```

Spell the sequence out only when something has to happen between the steps:
`Dui.startup` → `form.create_wnd(...)` → `form.post_quit_msg_when_closed(true)` →
`form.show_window` → `Dui.run` → `Dui.shutdown`.

## Build

Supported targets:

| Platform | dui backend | Values for `DUI_RUBY_PLATFORM` |
|---|---|---|
| macOS (Cocoa/AppKit) | native | `macos` |
| Windows | native (Win32) | `windows` |
| Linux | X11 | `linux-x11` |
| Linux | Wayland | `linux-wayland` |
| FreeBSD | X11 | `freebsd-x11` |
| FreeBSD | Wayland (dui's FreeBSD default) | `freebsd-wayland` |

`DUI_RUBY_PLATFORM=auto` (the default) detects the host: macOS/Windows directly,
FreeBSD as Wayland, Linux from the session (`WAYLAND_DISPLAY`/`XDG_SESSION_TYPE`),
falling back to X11. Pass the cache value explicitly to build the other backend, e.g.
`-DDUI_RUBY_PLATFORM=linux-wayland`.

dui itself is a prerequisite on every platform: build it, then install it into a
prefix. The bindings are consumed as an installed CMake package, not as a source
subtree: `dui::app`'s link list names targets that only exist inside dui's own build
tree, while the installed `duiConfig.cmake` reconstructs the whole closure — Skia, the
vendored image libraries, and the platform frameworks.

```sh
cmake --install <dui>/build --prefix .dui-prefix   # from the dui checkout, on this OS
```

Ruby's side needs the [Rice](https://github.com/ruby-rice/rice) gem (the Ruby analogue
of pybind11: a header-only C++ binding library):

```sh
gem install rice
```

Then, from this repository:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
```

The extension lands in `lib/dui/_native.bundle` on macOS and `lib/dui/_native.so`
elsewhere, and dui's theme resources are copied into `lib/dui/resources` next to it.
Then:

```sh
ruby -Ilib examples/hello.rb
```

or build and install a gem. The installer compiles the same CMake project, so it needs
the dui prefix too — pass it explicitly, because the gem is extracted somewhere else and
cannot see this repository's `.dui-prefix`:

```sh
gem build ruby_dui.gemspec
gem install ruby_dui-*.gem -- --with-dui-prefix=$PWD/.dui-prefix
ruby -e 'require "dui"; puts Dui::VERSION'
```

The installer detects the platform the same way CMake does; override it with
`-- --with-platform=linux-wayland` if needed. The gem packages the generated bindings
for **all** platforms and dui's theme resources, so it needs no dui source checkout —
only the installed prefix for linking. Add `--with-dui-src=/path/to/dui` to compile
from freshly generated bindings instead of the shipped ones.

### Platform notes

- **macOS** — Xcode command-line tools (C++20) and the Ruby that will load the
  extension. Ruby extensions resolve Ruby's symbols at load time, so no `libruby`
  linking is needed.
- **Linux** — a C++20 compiler plus the development packages dui was built against.
  X11: `libx11-dev`, `libfreetype-dev`, `libfontconfig1-dev` (and `libpng`/`libjpeg`
  for image formats). Wayland: the `libwayland-dev`/`wayland-protocols` set. The
  extension is a normal shared object; Ruby's symbols resolve from the interpreter.
- **Windows** — RubyInstaller with the Devkit (GNU make, MinGW-w64) or a
  Visual-Studio environment. There is no dynamic lookup on Windows, so the extension
  links the import library of the exact Ruby that will load it, read from that
  interpreter's `RbConfig`; MSVC additionally gets `/bigobj` (Rice's templates) and
  `/utf-8`. Build with `cmake -G "MSYS Makefiles"`/`-G Ninja` as appropriate for the
  toolchain in use.
- **FreeBSD** — dui's FreeBSD default is Wayland, so `auto` selects
  `freebsd-wayland`; pass `-DDUI_RUBY_PLATFORM=freebsd-x11` for the X11 backend. X11
  and Wayland packages are whichever dui itself was built against.
- **CEF and WebView2 controls are not bound** on any platform: dui enables them as
  optional features (on Windows CEF is on by default), and they are not part of dui's
  control factory, so the generator never sees them.

The bindings for all six platform/backend combinations are generated and checked in, and
`ctest` verifies them against dui's headers. Building and running the extension was
exercised on macOS in this checkout; Windows, Linux and FreeBSD need their own dui build
and toolchain, which is what the build selects through `DUI_RUBY_PLATFORM`.
`Dui::PLATFORM` reports the backend the loaded extension was built for, and the test
suite uses it to skip the checks a backend cannot satisfy: `Clipboard::SetClipboardText`
is a stub returning `false` on X11 and Wayland, and the X11 native leaves
`NativeWindow::OnFinalMessage` empty, so there a closed window is never deleted (the
liveness guard is still covered by replacing the control tree, whose deferred deletion
does run).

## How it is put together

| Concern | Where | Why it works the way it does |
|---|---|---|
| Liveness | `ext/guard.cpp`, `ext/dui_ruby.h` | dui owns every window and control, so a Ruby wrapper can outlive its object. Every bound method resolves its receiver through `RequireLive()`, which checks a `weak_ptr` on dui's own `WeakFlag` — reading only the control block, so it stays valid after the object is freed. A stale wrapper raises `Dui::DeadObjectError`. The same gate requires the calling thread to be the one that called `Dui.startup`, because dui itself is single-threaded; background threads go through `post_to_ui`. |
| Events | `ext/registry.cpp` | Handlers are stored Ruby-side and referenced by an integer, never captured in the C++ lambda: a captured `VALUE` would be released inside the message loop, where the GVL has been handed away. |
| GVL | `ext/app.cpp`, `ext/registry.cpp` | The message loop runs on the calling thread with the GVL released, so other Ruby threads keep working. Callbacks re-acquire it on re-entry (`rb_thread_call_with_gvl`), and skip the acquisition when Ruby is already driving (`CreateWnd`, `send_event`). |
| Window subclassing | `ext/ruby_window.cpp` | A Rice director dispatches dui's virtuals into Ruby. `on_init_window` runs Ruby first and then always chains to `WindowImplBase`, which needs the control tree to exist before it can bind the caption buttons. |
| 113 control classes | `tools/gen_bindings.rb` | Generated from dui's own control factory and headers, because a hand-written list of 113 is 113 chances to miss one. One directory per target platform, because dui declares different members behind the backend guards (`RichEdit` alone has four implementations). |
| Dynamic Ruby classes | `RegisterControlType` | Rice wraps a returned pointer as its *static* type, so `find()` would hand back a bare `Control`. Each generated registration installs an RTTI-keyed wrapper factory, and `WrapControl` dispatches on `typeid`, which is what makes `form.find("hello_btn")` a `Dui::Button`. |
| Out-parameters | `tools/gen_bindings.rb` | dui reports through out-parameters — `void GetSelectedDataItems(std::vector<size_t>&)` — and Ruby cannot pass a reference it never gets to see. A trailing non-const vector becomes the return value, and so does a trailing run of native references. |
| 33 + 36 + 190 events | `tools/gen_bindings.rb` | The `attach_*` binders: the shared ones bound once on `Control` and once on `WindowBase` and inherited from there, and the 190 a class declares itself (`CheckBox#attach_select`, `HyperLink#attach_link_click`, the twenty-odd on `ListCtrl`) bound on that class. `attach_event(name, ...)` covers the long tail. |
| ~600 control methods | `tools/gen_bindings.rb` | The per-class APIs — `Slider#set_value`, `TreeView`'s node handling, `Combo`'s items — derived from each header's own declarations. A method a registered ancestor already declares is left to that ancestor. |
| Layouts | `ext/bind_layout.cpp` | The eight layout classes plus the container's `get_layout`/`reset_layout`/`free_layout`. Ownership is dui's and mixed, so the file header spells out the handover. |
| Utilities | `ext/bind_utils.cpp` | `FilePath`, the clipboard, `open_url`/`show_message_box`, the file dialogs, and the tray icon. |
| Image decoding | `ext/bind_image.cpp` | `decode_image(path:` or `data:)` → `IBitmap`, whose `pixels` gives width×height×4 bytes. |
| Menus | `ext/bind_menu.cpp` | `Menu` and `MenuItem` are not in dui's control factory — they are windows and menu-owned items — so they are registered by hand. |
| Managers | `ext/bind_managers.cpp` | Named colours, language tables, the open-window list, font ids, icons and DPI awareness, as free functions over `GlobalManager`. |
| Arguments | `ext/dui_ruby.h` | Rice 4.12's own conversion for a registered-class parameter does not survive a value of the wrong type: it dereferences a null data type and takes the interpreter down. Every generated method whose signature mentions a dui class therefore takes a `Rice::Object` and goes through `ToControl`/`ToStruct`/`ToEnum`, which check the Ruby class first and raise `TypeError` — and, for controls, check liveness at the same time. The value types also accept Ruby shorthands (an Integer for `UiFixedInt`, `[w, h]` for `UiSize`), which is what keeps `set_fixed_width(120, true, true)` readable. |
| Value types and enums | `ext/bind_types.cpp` | `UiRect`, `UiSize`, `UiMargin`, `UiPadding`, `UiPoint`, `UiFixedInt`, `UiColor`, `UiFont` and the alignment/state/cursor enums that a few hundred signatures take as arguments. |
| EventType, 156 values | `tools/gen_bindings.rb` | Generated from `dui_defs.h`, since hand-writing the list is not a thing anyone should do. |
| XML mode | verified by `tests/test_xml_mode.rb` | A window overrides `get_skin_folder`/`get_skin_file` and WindowBuilder parses the layout. The bindings were built for code mode; this checks that XML mode rides along, which it does. |
| Timers | `ext/app.cpp` | `set_timer(callable, ms, repeat:, owner:)`. The owner matters: dui cancels a timer whose weak flag expires, and a default-constructed weak flag is *already* expired — so an ownerless timer needs one that never expires, which the registry holds. |
| Cross-platform | `CMakeLists.txt`, `ext/extconf.rb`, `tools/gen_bindings.rb` | `DUI_RUBY_PLATFORM` selects the platform directory compiled; the generator knows macOS, Windows, Linux (X11/Wayland) and FreeBSD (X11/Wayland), and one checkout generates all of them because the implementation check scans dui's sources instead of the host's symbol table. |
| The generator checks | `tools/gen_bindings.rb` | *Declared is not implemented*: dui declares `WindowBase::AttachWindowDisplayScaleChangedMsg` and never defines it, and taking its address produces an extension that fails to load — so each out-of-line event binder is confirmed against `libdui.a` first. *Platform variants are not interchangeable*: `RichEdit.h` includes one of three implementations per platform, so only the headers the target compiles are parsed. |

### What the generator checks rather than assumes

- **Declared is not implemented.** Taking the address of a declared-but-undefined
  function produces a bundle that only fails when the interpreter resolves it, so the
  generator checks the symbol table of `libdui.a` and reports what it drops.
- **The base must be the nearest one.** A base that is merely *an* ancestor compiles
  and silently flattens the Ruby hierarchy, so `ext/gen/base_asserts.h` verifies the
  choice at compile time.
- **A pointer return is handed out through a wrapper.** Returning it raw would leave
  the object out of the liveness table, and an unrecorded object reads as dead the
  first time anything touches it.

## Notes on dui behaviour worth knowing

- **Closing the last window with `post_quit_msg_when_closed(true)` ends the message
  loop before the window is destroyed.** `PostCloseWindow` posts the quit message, and
  the message that actually deletes the window is processed afterwards — so when
  `run` returns, the window object is still alive and its Ruby wrapper still works.
  Leaking it at process exit is harmless, but a wrapper held past that point is only
  safe because of the liveness guard, not because the object is gone.
- **`Dui.startup`/`Dui.shutdown` are terminal.** A process gets one application:
  `shutdown` releases dui's global state, and nothing works afterwards.
- **All strings are UTF-8 `std::string`** on every platform, so Ruby `String` maps
  across directly.
- **A wrong argument type is a `TypeError`, never a crash.** The generated bindings
  check the Ruby class of every argument that names a dui class; passing an Integer
  where a `UiFixedInt` is wanted raises, and so does using a wrapper whose control has
  been destroyed.
- **`send_event("mouse_enter")` raises.** dui's `Control::SendEventMsg` deliberately
  routes mouse enter and leave around the callback list, because the hover handler
  fires them itself. Sending one would run to completion and deliver nothing.
- **A timer's owner is its cancellation token.** `set_timer(..., owner: control)`
  makes dui stop the timer when that control dies, which is the difference between a
  periodic callback that survives its control and one that does not.
- **A layout is owned by whoever installed it last.** `reset_layout` hands the
  previous layout back, and the caller releases it with `free_layout`. A layout
  wrapper still pointing at a freed layout raises rather than reaching into freed
  memory.
- **`MenuItem` is not a factory class.** `Dui.create_by_name("MenuItem")` does not
  exist; a menu item is constructed against the menu that owns it, and `#type`
  reports its base's name (`ListBoxItem`), as dui does.
- **Image pixels are in the platform's native channel order.** Verified as RGBA on
  macOS, but Skia's N32 layout differs by platform, so check before relying on it.
  Alpha is premultiplied per the bitmap's alpha type.

The porting decisions that differ from pydui -- Rice versus pybind11, the conversion
bug worked around above, dynamic wrappers, the director and constructors -- are written
up in [docs/PORTING.md](docs/PORTING.md).

## Known gaps

- **The property grid's rows and the list control's sub-objects are not registered.**
  dui builds those itself and hands one back from an `Add*`/`Get*` call; they are not
  entries in its control factory, so the generator does not see them. A generated
  method whose signature mentions one is skipped rather than bound. pydui registers
  those classes by hand (`bind_propertygrid.cpp`, `bind_listctrl.cpp`); ruby_dui does
  not yet, so the property grid's data API and the list control's column/item API are
  unreachable until that is ported.
- **There are no type stubs (`sig/dui.rbs`).** pydui generates `.pyi` files from the
  built module; the equivalent for Ruby would be an RBS generator over the same
  generated tables, which is not written yet.
- **`IBitmap` is a plain value wrapper** rather than a registered `Rice::Data_Object`
  for dui's `shared_ptr`, because Rice's shared_ptr support hands Ruby a `Std::` wrapper
  that needs `.get` at every call. The Ruby class exposes `width`, `height`, `size`,
  `pixels` and `clone`, which is the useful surface.

## Layout

```
tools/dui_parse.rb       parsers for dui's control factory, macros and headers
tools/dui_types.rb       the C++ type vocabulary a generated binding can accept
tools/gen_bindings.rb    emits ext/gen/ -- run it, do not edit that directory
ext/                     hand-written bindings, liveness, event bridge, app lifetime
ext/gen/<platform>/      generated control registrations, one directory per target
                         platform (checked in, reviewed in diffs)
lib/dui.rb               the public facade: run_window, create_by_name, resources
lib/dui/resources/       dui's theme resources, staged by the build
tests/                   conformance across all control classes, events, lifetime,
                         plus one per feature area: controls, layouts, utilities,
                         images, XML mode
examples/hello.rb        a complete window, two ways
examples/controls.rb     a window with a selection of controls
examples/hello_xml.rb    XML mode
```

`ctest` includes a `--check` run of the generator: the bindings are generated from a
different repository and checked in, so a dui that has moved on would otherwise leave
them describing classes that no longer exist.

## License

MIT. See [LICENSE](LICENSE).
