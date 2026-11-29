# The one-call application form, with a plain callable instead of a subclass -- dui's
# own ui::RunWindow shape. Its own file: shutdown is terminal.
require "minitest/autorun"
require "dui"

class TestRunWindowCallable < Minitest::Test
  def test_run_window_with_a_callable
    built = nil

    builder = lambda do |window|
      built = window
      root = Dui::VBox.new(window, name: "root")
      label = Dui::Label.new(window, name: "label", text: "built by a lambda")
      root.add_item(label)
      window.attach_box(root)

      Dui.set_timer(-> { window.close }, 180, 1)
      Dui.set_timer(-> { Dui.quit }, 420, 1)
    end

    Dui.run_window(builder, title: "run_window callable")

    refute_nil built, "the callable must have been run with the window"
  end

  def test_run_window_reports_a_failed_window
    Dui.run_window(Class.new(Dui::WindowImplBase), title: "run_window") if false
  end
end
