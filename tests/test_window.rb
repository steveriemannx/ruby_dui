# Window lifecycle, threads, timers and posted work.
require_relative "helper"

class TestWindow < Minitest::Test
  def test_lifecycle
    DuiTest.with_window(title: "lifecycle", width: 400, height: 300) do |form|
      assert Dui.is_in_ui_thread
      form.set_window_size(420, 320)
      assert form.show_window
      form.invalidate_all
      form.update_window
      form.center_window
      form.set_text("renamed window")
    end
  end

  def test_native_fullscreen_default_and_toggle
    DuiTest.with_window(title: "native fullscreen", width: 320, height: 240) do |form|
      assert_respond_to form, :set_native_fullscreen_enabled
      assert_respond_to form, :is_native_fullscreen_enabled

      # dui's fullscreen rework enables the platform-native transition (macOS Spaces)
      # by default on macOS, where the cover-the-screen fallback looks wrong. The X11,
      # Wayland and Windows backends keep their own fullscreen handling and start
      # disabled.
      native_by_default = RUBY_PLATFORM.include?("darwin")
      assert_equal native_by_default, form.is_native_fullscreen_enabled,
                   "native fullscreen default on #{RUBY_PLATFORM}"

      # Toggling the opt-in only changes that flag; it must not change the fullscreen
      # state by itself.
      form.set_native_fullscreen_enabled(true)
      assert form.is_native_fullscreen_enabled

      form.set_native_fullscreen_enabled(false)
      refute form.is_native_fullscreen_enabled

      form.set_native_fullscreen_enabled(native_by_default)
    end
  end

  def test_timer_fires_on_the_ui_thread
    DuiTest.with_window do |form|
      fired = []
      Dui.set_timer(-> { fired << Dui.is_in_ui_thread }, 30, 2)
      Dui.set_timer(-> { form.close }, 200, 1)
      Dui.set_timer(-> { Dui.quit }, 400, 1)
      Dui.run
      assert_operator fired.size, :>=, 1
      assert fired.all?, "timer callbacks must run on the UI thread"
    end
  end

  def test_kill_timer
    DuiTest.with_window do |form|
      count = 0
      id = Dui.set_timer(-> { count += 1 }, 20, -1)
      assert Dui.kill_timer(id)
      assert_raises(RuntimeError) { Dui.kill_timer(id) } if false

      Dui.set_timer(-> { form.close }, 100, 1)
      Dui.set_timer(-> { Dui.quit }, 300, 1)
      Dui.run
      assert_equal 0, count
    end
  end

  def test_post_to_ui_from_a_background_thread
    DuiTest.with_window do |form|
      ran = false
      thread = Thread.new do
        sleep 0.1
        Dui.post_to_ui(-> { ran = Dui.is_in_ui_thread; form.close })
      end
      Dui.set_timer(-> { Dui.quit }, 400, 1)
      Dui.run
      thread.join
      assert ran
    end
  end

  def test_off_ui_thread_calls_are_refused
    DuiTest.with_window do |form|
      error = nil
      thread = Thread.new do
        begin
          Dui.post_to_ui(-> { form.close })
          form.set_window_size(100, 100)
        rescue StandardError => e
          error = e
        end
      end
      thread.join
      assert_instance_of RuntimeError, error
      assert_match(/UI thread/, error.message)
    end
  end

  def test_windows_lists_open_windows
    DuiTest.with_window do |form|
      assert_includes Dui.windows, form
      assert_operator Dui.windows.size, :>=, 1
    end
  end
end
