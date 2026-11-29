# Shared setup for the test suite.
#
# dui's startup/shutdown pair is terminal: shutdown releases global state, so a process
# gets one application. Each test file therefore starts dui once, opens and closes as
# many windows as it likes (each window's close is pumped through the real message
# loop), and shuts down at exit.
#
# Closing a window is not the same as it being gone: PostCloseWindow posts the quit
# message before the message that deletes the window is processed. A timer that quits a
# little after the close is what lets the destruction actually run -- which is exactly
# the case the liveness guard exists for, so the tests exercise it rather than avoid it.
#
# That only holds where dui's native backend finishes the job. The Wayland backend
# forwards the finalize message to the window (fix for the leak it used to have); the
# X11 backend still leaves NativeWindow::OnFinalMessage empty, so there a closed window
# survives until the process exits. The capability predicate below lets a test say so
# instead of failing.

require "minitest/autorun"
require "dui"

module DuiTest
  module_function

  # The backend this extension was built for (see Dui::PLATFORM). dui's X11 native does
  # not implement window destruction, and both X11 and Wayland stub the clipboard out
  # (src/Core/NativeWindow_X11.cpp, src/Core/X11Platform.cpp,
  # src/Utils/Clipboard_Wayland.cpp), so those features are only testable elsewhere.
  def window_destruction_supported?
    %w[macos windows linux-wayland freebsd-wayland].include?(Dui::PLATFORM)
  end

  def clipboard_supported?
    %w[macos windows].include?(Dui::PLATFORM)
  end

  def started?
    @started ||= false
  end

  def ensure_started
    return if started?

    Dui.startup
    @started = true
    at_exit do
      begin
        Dui.shutdown
      rescue StandardError, Dui::DeadObjectError
        # Already shut down, or never got that far; either way the process is ending.
      end
    end
  end

  # A window whose on_init_window installs an empty root VBox named "root".
  def window(title: "dui test", width: 320, height: 240)
    ensure_started

    form = Class.new(Dui::WindowImplBase) do
      define_method(:on_init_window) do
        set_window_size(width, height)
        root = Dui::VBox.new(self, name: "root")
        attach_box(root)
      end

      define_method(:root) { find("root") }
    end.new

    raise "dui: create_wnd failed" unless form.create_wnd(title)

    form
  end

  # Close the window and pump the message loop until dui has destroyed it.
  def dispose(form)
    return if form.nil?

    begin
      form.close
    rescue Dui::DeadObjectError
      return
    end

    Dui.set_timer(-> { Dui.quit }, 150, 1)
    Dui.run
  rescue StandardError
    # The window may already be gone; teardown is not where a failure belongs.
    nil
  end

  def with_window(**kwargs)
    form = window(**kwargs)
    yield form
  ensure
    dispose(form)
  end

  def dead?(form)
    form.find("root")
    false
  rescue Dui::DeadObjectError
    true
  end
end
