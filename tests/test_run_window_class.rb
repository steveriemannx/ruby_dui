# The one-call application form: Dui.run_window with a WindowImplBase subclass.
#
# A file of its own because shutdown is terminal -- a process gets one application, and
# run_window both starts and stops it.
require "minitest/autorun"
require "dui"

class TestRunWindowClass < Minitest::Test
  def test_run_window_with_a_class
    clicks = 0
    label_after_click = nil
    tracked_label = nil

    form_class = Class.new(Dui::WindowImplBase) do
      define_method(:on_init_window) do
        self.set_window_size(400, 300)
        root = Dui::VBox.new(self, bkcolor: "bk_wnd_darkcolor")
        label = Dui::Label.new(self, name: "label", text: "before")
        button = Dui::Button.new(self, name: "btn", text: "press")
        button.attach_click do |_args|
          clicks += 1
          label.set_text("clicked #{clicks}")
          true
        end
        root.add_item(label)
        root.add_item(button)
        attach_box(root)

        # What the driver thread would do in a real event-driven application: close the
        # window, then let the loop drain so the window is actually destroyed.
        Dui.set_timer(-> { find("btn").send_event("click") }, 60, 1)
        Dui.set_timer(-> { close }, 180, 1)
        Dui.set_timer(-> { Dui.quit }, 420, 1)
      end
    end

    # run_window blocks until the quit timer fires, then shuts dui down.
    Dui.run_window(form_class, title: "run_window") do
      nil
    end

    assert_equal 1, clicks
  end
end
