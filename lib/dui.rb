# ruby_dui -- Ruby bindings for dui, the Skia-rendered C++ UI library.
#
# dui builds cross-platform Skia-rendered windows from XML layouts, generated code, or
# plain code. These bindings expose the pure-code mode: build the control tree from
# Ruby, and attach Ruby callables as event handlers.
#
#     require "dui"
#
#     class MainForm < Dui::WindowImplBase
#       def on_init_window
#         self.set_window_size(800, 600)
#         root = Dui::VBox.new(self, bkcolor: "bk_wnd_darkcolor")
#         label = Dui::Label.new(self, name: "hello", text: "Hello, dui!")
#         button = Dui::Button.new(self, name: "go", text: "Click Me")
#         button.attach_click { |args| label.set_text("Hello from Ruby!"); true }
#         root.add_item(label)
#         root.add_item(button)
#         attach_box(root)
#       end
#     end
#
#     Dui.run_window(MainForm, title: "Hello")
#
# Everything must happen on one thread -- the process's main thread. dui's UI thread is
# not a separate thread, and macOS only tolerates AppKit calls from the main one, so
# startup, window creation and the message loop all belong there. run releases the GVL
# while it pumps, which is what lets other Ruby threads keep working.

require_relative "dui/_native"

module Dui
  # Classes that are controls by descent but that dui's factory does not build, so they
  # are not reachable through create_by_name. MenuItem is the one today: it reports
  # "ListBoxItem" from GetType() -- its base's name -- and constructing one without the
  # menu that owns it would produce an item belonging to nothing.
  EXCLUDED_CONTROL_CLASSES = ["MenuItem"].freeze

  # The native module defines `Dui.startup`; the Ruby wrapper below adds the resource
  # lookup and keeps the native one reachable under a name of its own.
  class << self
    alias_method :__native_startup, :startup
  end

  # Every control class dui's factory can build, discovered by inspection rather than
  # from a generated list: each class already carries its dui name as #type, so a list
  # would add nothing and would be one more thing able to drift.
  def self.control_types
    @control_types ||= constants.each_with_object({}) do |name, found|
      object = const_get(name)
      next unless object.is_a?(Class)
      next if object == WindowImplBase || object == Window || object == WindowBase
      next if EXCLUDED_CONTROL_CLASSES.include?(name.to_s)
      next unless object == Control || object < Control

      found[name.to_s] = object
    end.freeze
  end

  # The value types, enums and layout classes, for the tests' conformance sweep.
  def self.registered_types
    control_types.keys.sort
  end

  # Where dui's theme resources live.
  #
  # Checked in order: the DUIRUBY_RESOURCES environment variable, the copy shipped
  # inside this package, then the development prefix this repository builds against.
  # dui's own lookup is not consulted -- it resolves against the Ruby interpreter's
  # directory, which is never where a package keeps its data.
  def self.default_resource_dir
    override = ENV["DUIRUBY_RESOURCES"]
    return File.expand_path(override) if override && !override.empty?

    packaged = File.expand_path("dui/resources", __dir__)
    return packaged if File.directory?(packaged)

    prefix = File.expand_path("../.dui-prefix/share/dui/resources", __dir__)
    return prefix if File.directory?(prefix)

    raise "dui resources not found. Set DUIRUBY_RESOURCES to the directory containing " \
          "global.xml and the theme folders (dui's share/dui/resources)."
  end

  class << self
    # Initialise dui. Call once, on the main thread, before creating windows.
    def startup(resource_dir = nil)
      __native_startup(resource_dir ? File.expand_path(resource_dir.to_s) : default_resource_dir)
    end

    # Open a window and run until it closes -- the whole application in one call.
    #
    # Mirrors dui's own ui::RunWindow, which exists because spelling the sequence out
    # is boilerplate: initialise, create the window, arrange for closing it to end the
    # loop, show it, pump, tear down.
    #
    # `target` is either a WindowImplBase subclass, or a plain callable taking the
    # window -- the Qt-like form for windows that need no subclass of their own:
    #
    #     Dui.run_window(MainForm, title: "Hello")
    #
    #     build = lambda do |window|
    #       root = Dui::VBox.new(window)
    #       ...
    #       window.attach_box(root)
    #     end
    #     Dui.run_window(build, title: "Hello")
    #
    # Returns when the window closes, having shut dui down. shutdown is terminal, so
    # this runs one application -- call it once, from the main thread.
    def run_window(target, title: "dui", resource_dir: nil)
      factory =
        if target.is_a?(Class)
          target
        else
          # A callable rather than a class: wrap it so it runs at the point a
          # subclass's on_init_window would, which is the only moment the control tree
          # can be built.
          Class.new(WindowImplBase) do
            define_method(:on_init_window) { target.call(self) }
          end
        end

      startup(resource_dir)

      form = factory.new
      raise "dui: could not create the window #{title.inspect}" unless form.create_wnd(title)

      # Both of these are what ui::RunWindow does, and both matter: without the first
      # the loop never ends, and without the second the first frame can come up blank.
      form.post_quit_msg_when_closed(true)
      form.show_window
      form.invalidate_all
      form.update_window

      run
      shutdown
    end

    # Create a control by its dui class name, e.g. "Button".
    #
    # The name is the same string XML uses for the class attribute and the same one
    # Control#type reports.
    def create_by_name(type_name, parent, **attributes)
      klass = control_types[type_name.to_s]
      raise KeyError, "unknown dui control type: #{type_name.inspect}" if klass.nil?

      klass.new(parent, **attributes)
    end
  end

  # Control is abstract only in the sense that it has no content; dui's factory builds
  # it, so `Dui::Control.new(window)` is a valid (if empty) control.
  #
  # The constructor shape -- parent positional, attributes as keywords -- lives here
  # rather than in each generated class: a class-level `new` defined on Control is
  # inherited by every control, and each generated class supplies the __create C++
  # factory that knows which dui type to construct.
  class Control
    class << self
      def new(parent, **attributes)
        __create(parent, attributes)
      end
    end
  end

  # WindowImplBase is the class Ruby subclasses. Rice's constructor has to run first:
  # it is what builds the C++ window and hands the wrapper a C++ object. After that,
  # the wrapper is registered with the runtime (which keeps it alive for as long as the
  # window dispatches into it) and ownership is transferred to dui, which deletes the
  # window itself when it closes.
  class WindowImplBase
    # `super` from a method defined on this class looks in Window, not back at Rice's
    # initialize on this same class, so the native one is aliased before being wrapped.
    alias_method :__native_initialize, :initialize

    def initialize(*)
      __native_initialize
      Dui.__bind_window(self)
    end
  end
end

# Release the native callback and window tables while the interpreter is still
# healthy. Dui.shutdown does this too; the hook covers the program that exits without
# calling it. Native objects left behind are leaked rather than freed, which is safe at
# exit -- the danger is the other way round, freeing a Ruby object after the interpreter
# has gone.
at_exit { Dui._clear_registry }
