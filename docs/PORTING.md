# Porting notes: pydui to ruby_dui

This project is the Ruby sibling of [pydui](../pydui), the Python bindings for the same
dui checkout. The architecture is deliberately the same — liveness guard, integer-keyed
event registry, generated control table, GVL/GIL released around the message loop — but
Ruby and Rice are not Python and pybind11, and a few things had to be solved
differently. This note records the differences, because they are the parts a future
change is most likely to get wrong.

## The binding library

| | pydui | ruby_dui |
|---|---|---|
| Binding layer | pybind11 | [Rice](https://github.com/ruby-rice/rice) 4.x (header-only, the pybind11 analogue) |
| Build | scikit-build-core + CMake | CMake, plus an `ext/extconf.rb` bridge so `gem install` runs the same CMake build; `DUI_RUBY_PLATFORM` selects the target platform |
| Thread release | `py::gil_scoped_release` / `gil_scoped_acquire` | `rb_thread_call_without_gvl` / `rb_thread_call_with_gvl` |
| Shared parser | `tools/dui_parse.rb` | a Ruby port of pydui's parser, so both projects read dui's declarations the same way; the toolchain has no Python dependency |

## Liveness

The guard is the same design: dui's own `weak_ptr<WeakFlag>` is recorded per address,
and every bound method resolves its receiver through it. The difference is where the
check lives.

pybind11 hands a bound method the wrapper, so pydui's `Live<T>(py::handle)` can check
before unwrapping. Rice unwraps first and hands the method a `T&`, so the generated
lambda takes `T& self` and its first statement is `dui_ruby::RequireLive(&self);`. Only
the address is touched, never the storage, which is what keeps it safe after dui
deletes the object.

`Dui::DeadObjectError` is raised through Rice's exception-handler hook: a
`DeadObjectError` thrown from a binding is rethrown as a Ruby exception of that class,
while everything else falls through to Rice's own `std::exception` translation.

## A Rice bug this project works around

Rice 4.12's conversion for a **registered class** parameter does not survive a value of
the wrong type. `From_Ruby<T&>::convert` throws a `std::runtime_error` from `unwrap()`,
but the `NativeMethod` call path dereferences the null data-type before the exception is
translated; passing `Integer` where a `Dui::UiMargin` is wanted segfaults the
interpreter. This was confirmed with a standalone Rice extension that binds only a
`void take(const Point&)`.

The generated bindings therefore take `Rice::Object` for every parameter whose type is
a dui class — control, window, layout, value struct or enum — and convert through the
checked helpers in `ext/dui_ruby.h` (`ToControl`, `ToWindow`, `ToLayout`, `ToStruct`,
`ToStructRef`, `ToEnum`). Those check `rb_obj_is_kind_of` first, so a wrong type is a
`TypeError`, and a dead control is caught in the same place. Hand-written bindings that
take control pointers follow the same rule.

The value types also accept Ruby shorthands — an Integer for `UiFixedInt`, `[w, h]` for
`UiSize`, `[l, t, r, b]` for `UiRect` — which is what keeps `set_fixed_width(120, true,
true)` readable without making every argument conversion implicit.

## Dynamic Ruby classes

pybind11 discovers the dynamic type of a returned pointer with `typeid`, so
`form.find("hello_btn")` hands back a `Button`. Rice wraps a pointer as its *static*
type. Each generated registration installs an RTTI-keyed wrapper factory
(`RegisterControlType`), and `WrapControl` dispatches on `typeid(*control)`, which is
what preserves the dynamic class through `find`, `get_parent`, out-parameters and
vector-of-control returns.

Identity follows from that being a handle API: two wrappers can point at the same dui
object, so `Control#==`/`#eql?`/`#hash` compare the C++ address. Ruby's default equality
would otherwise make `find("x") == control` false.

## Windows and the director

Rice's director is the pybind11 trampoline analogue: `RubyWindowImplBase : public
ui::WindowImplBase, public Rice::Director` dispatches every overridable virtual into the
Ruby wrapper. The same two exceptions as pydui apply:

- `on_init_window` runs Ruby first and then always chains to the C++ base, which binds
  the caption buttons and needs the control tree to exist.
- `OnFinalMessage` is not overridable — it is `delete this`, and the control tree is
  already gone. It only releases the registry's hold on the wrapper.

One Rice-specific wrinkle: a Ruby method defined on `WindowImplBase` cannot reach Rice's
`initialize` with `super`, because `super` looks in the superclass rather than earlier
definitions on the same class. `lib/dui.rb` aliases the native initializer first
(`__native_initialize`) and calls that, then registers the wrapper and transfers
ownership to dui.

## Constructors

pybind11's `py::init` accepts a factory that receives the Python object, so pydui's
`MakeControl<T>` can apply keyword attributes and note the object for liveness in one
place. Rice's constructors cannot, so the shape is:

- Rust-free controls: `Label.new(parent, **attributes)` is a Ruby class method defined
  once on `Control`; it calls the generated `__create` singleton function, which runs
  the C++ `MakeControl<T>` (construct, apply attributes, note liveness, wrap
  non-owning).
- Windows: Rice's `define_constructor` + `Constructor<RubyWindowImplBase, Object>`,
  wrapped by the Ruby `initialize` described above.
- Layouts: singleton `new` that wraps non-owning, because dui's layout ownership is
  mixed (`Box::ResetLayout` hands the old one back) and there is no single right moment
  for Ruby to delete one.

## Events and the registry

Same design: the Ruby callable lives in a Ruby-side table and the C++ lambda captures
only an integer id. The table is a Ruby `Hash` held in a `rb_gc_register_address`'d
global, so Ruby's GC marks the procs; a C++ `unordered_map<int, VALUE>` would not be
seen by the GC.

The class-specific events needed one extra step. Many dui controls are typedefs of
template instantiations — `CheckBox` is `CheckBoxTemplate<Control>` — so their `Attach*`
binders are declared on the template, not on the factory name. The generator resolves
the typedef and binds
`&ui::CheckBoxTemplate<ui::Control>::AttachSelect` on the `CheckBox` class. Without
that, `attach_select` was simply missing on every check box; the test suite now covers
it.

## No docstrings

Rice 4.x's `define_method` and friends take only `Arg` objects after the function, so
the docstrings pydui attaches at every binding have no equivalent. Documentation lives
in the README and the C++ comments instead; the generated code is intentionally terse.

`IBitmap` is the one place where the wrapper type differs: dui returns a
`shared_ptr<IBitmap>`, and Rice's `define_shared_ptr` would hand Ruby a `Std::` wrapper
that needs `.get` at every call. `RubyBitmap` holds the `shared_ptr` inside an ordinary
Rice value, so `Dui.decode_image(...)` returns a plain object with `width`, `height`,
`size`, `pixels` and `clone`.

## Cross-platform generation

pydui's generator has a `--platform` flag but its build never sets it: the bindings are
generated once, on macOS, and checked in flat. These bindings support

    macos, windows, linux-x11, linux-wayland, freebsd-x11, freebsd-wayland

and there are two things that had to change for that to be honest rather than nominal.

**Symbol checking no longer uses the host's library.** pydui confirms that an out-of-line
event binder is implemented by looking for its name in `libdui.a`'s symbol table. That
table belongs to the host that built dui, so generating Windows bindings on macOS would
check the wrong library and could silently drop a real event (or keep a missing one).
`dui_parse.rb` instead scans `dui/src/**/*.{cpp,cc,cxx,mm}` for the declaration's
definition. On macOS the two methods agree exactly on every candidate; the scan is also
what lets one checkout produce all six platform directories.

**Platform guards have to evaluate like the preprocessor.** The earlier version treated
any `#if` it could not reduce as true. That is safe for a single-platform build, where
the platform macro is supplied from outside, but it makes `#if (DUI_WAYLAND)` true on
X11 too — and Wayland and X11 select different headers (`NativeWindow_*`, `RichEdit_*`,
`MessageLoop_*`). Undefined identifiers now evaluate to 0; comparisons, arithmetic and
`__has_include` still fall back to "keep", because guessing those is worse than parsing
a declaration that may not be compiled.

The generated output lives in `ext/gen/<platform>/`. CMake picks one directory from
`DUI_RUBY_PLATFORM` (auto-detected, overridable) and adds it to the include path, so the
hand-written sources include `"bind_events.h"` / `"register_all.inc"` with no platform
name in the include. `ctest`'s drift check runs the generator with `--all --check`, so a
dui change that affects any platform is caught by a single host.

**Windows is the one link-model difference.** macOS and ELF systems resolve Ruby's
symbols from the interpreter at load time (`-undefined dynamic_lookup` on Darwin, plain
undefined-symbol tolerance on Linux/FreeBSD). Windows has none of that: the extension
links the import library of the exact Ruby that will load it, located from that
interpreter's `RbConfig` (`LIBRUBYARG_SHARED`/`libdir`) rather than from a separate
`FindRuby` that might pick a different Ruby. MSVC also gets `/bigobj` — Rice's templates
exceed the default object section count — and `/utf-8`.
