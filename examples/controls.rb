# A window with a selection of dui's controls, wired to Ruby handlers.
#
#     ruby -Ilib examples/controls.rb
#
# Close the window to exit. This is the same pure-code style as hello.rb, just with
# more of the control set: a check box, a progress bar, a list box and a scrollable
# content area.
require "dui"

class ControlsForm < Dui::WindowImplBase
  def on_init_window
    set_window_size(720, 560)

    root = Dui::VBox.new(self, bkcolor: "bk_wnd_darkcolor", visible: "true")
    root.add_item(build_caption)

    # A scroll box so the content can outgrow the window.
    scroller = Dui::VScrollBox.new(self, width: "stretch", height: "stretch")
    content = Dui::VBox.new(self, bkcolor: "bk_wnd_darkcolor", padding: "16")

    @status = Dui::Label.new(self, name: "status", text: "Ready",
                             height: "28", margin: "0,0,0,12")
    content.add_item(@status)

    button = Dui::Button.new(self, text: "Increment progress",
                             class_: "btn_global_blue_80x30",
                             width: "160", height: "32", margin: "0,0,0,12")
    @progress = Dui::Progress.new(self, width: "stretch", height: "16",
                                  margin: "0,0,0,12")
    @progress.set_value(25.0)
    @progress_value = 25.0
    button.attach_click { |_args| increment_progress; true }
    content.add_item(button)
    content.add_item(@progress)

    @check = Dui::CheckBox.new(self, text: "Enable the extra option",
                               margin: "0,0,0,12")
    @check.attach_select { |_args| toggle_option; true }
    content.add_item(@check)

    content.add_item(Dui::Label.new(self, text: "A list:",
                                    height: "24", margin: "8,0,0,4"))
    list = Dui::VListBox.new(self, width: "stretch", height: "140")
    %w[First Second Third Fourth].each do |text|
      item = Dui::ListBoxItem.new(self, text: text, height: "28")
      item.attach_click { |_args| @status.set_text("Selected #{text}"); true }
      list.add_item(item)
    end
    content.add_item(list)

    scroller.add_item(content)
    root.add_item(scroller)
    attach_box(root)
  end

  private

  def build_caption
    caption = Dui::HBox.new(self, name: "window_caption_bar", width: "stretch",
                            height: "36", bkcolor: "bk_wnd_lightcolor")
    caption.add_item(Dui::Label.new(self, name: "window_caption_title",
                                    text: "Controls", valign: "center",
                                    margin: "8,0,0,0", mouse_enabled: false))
    caption.add_item(Dui::Control.new(self, width: "stretch", mouse_enabled: false))
    caption.add_item(Dui::Button.new(self, name: "closebtn", class_: "btn_wnd_close_11",
                                     width: "40", height: "stretch"))
    caption
  end

  def increment_progress
    @progress_value = (@progress_value + 15.0) % 100.0
    @progress.set_value(@progress_value)
    @status.set_text(format("Progress: %.0f%%", @progress_value))
  end

  def toggle_option
    @status.set_text(@check.is_checked? ? "Option enabled" : "Option disabled")
  end
end

if __FILE__ == $PROGRAM_NAME
  Dui.run_window(ControlsForm, title: "dui Controls")
end
