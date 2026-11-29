# A dui window built entirely from Ruby.
#
# Shows the two ways to write an application. Both produce the same window; the
# difference is only how it is started.
#
#     ruby -Ilib examples/hello.rb
require "dui"

# ---------------------------------------------------------------------------
# 1. A window class, started with one call.
#
# This is the form to reach for as soon as the window has state or more than one
# handler: the methods are ordinary Ruby, and self is the window.
# ---------------------------------------------------------------------------

class MainForm < Dui::WindowImplBase
  def on_init_window
    set_window_size(800, 600)
    # On macOS WindowImplBase draws the caption bar itself -- traffic lights at the
    # left -- and puts a title centered on the bar in it, from the window text. This
    # is what turns the title on; without it the framework adds no title at all.
    set_show_caption_title(true)

    root = Dui::VBox.new(self, bkcolor: "bk_wnd_darkcolor", visible: "true")

    # The caption bar. WindowImplBase finds closebtn/minbtn/maxbtn/restorebtn by name
    # and wires their behaviour automatically -- but only if the controls already exist
    # when it runs, which is why this body runs before the C++ base does.
    caption = Dui::HBox.new(self, name: "window_caption_bar", width: "stretch",
                            height: "36", bkcolor: "bk_wnd_lightcolor")
    unless RUBY_PLATFORM.include?("darwin")
      # The other backends take the title from a control named "window_caption_title",
      # so one has to exist for them to fill in. The 40px gutter on the left mirrors
      # the close button on the right, which is what centers the stretched title's text
      # on the bar rather than nudging it 20px left. macOS gets the same centering from
      # the framework's own title.
      caption.add_item(Dui::Control.new(self, width: "40", mouse_enabled: false))
      caption.add_item(Dui::Label.new(self, name: "window_caption_title", text: "Hello",
                                      width: "stretch", height: "stretch",
                                      text_align: "hcenter,vcenter", mouse_enabled: false))
    end
    caption.add_item(Dui::Button.new(self, name: "closebtn", class_: "btn_wnd_close_11",
                                     width: "40", height: "stretch", margin: "0,0,0,2",
                                     tooltip_text: "Close"))
    root.add_item(caption)

    # The content area. A floating-layout Box takes the rest of the window, and the VBox
    # inside it is centered in both directions -- a VBox stacks its children from the
    # top, so the centering has to happen in the floating Box around it.
    content = Dui::Box.new(self, name: "content")
    center = Dui::VBox.new(self, valign: "center", halign: "center", height: "100")

    @label = Dui::Label.new(self, name: "hello_label", text: "Hello, dui!",
                            height: "40", width: "100%",
                            text_align: "hcenter,vcenter", margin: "0,0,0,16")
    center.add_item(@label)

    button = Dui::Button.new(self, name: "hello_btn",
                             class_: "btn_global_blue_80x30", text: "Click Me",
                             halign: "center", width: "90", height: "32")
    button.attach_click { |_args| @label.set_text("Hello from Ruby!"); true }
    center.add_item(button)

    content.add_item(center)
    root.add_item(content)
    attach_box(root)
  end
end

# ---------------------------------------------------------------------------
# 2. No class at all, when the window has no state to keep.
#
# run_window accepts a plain callable as well as a class, which is dui's own
# ui::RunWindow shape. The callable is called with the window, at the point a
# subclass's on_init_window would run.
# ---------------------------------------------------------------------------

def build_hello(window)
  root = Dui::VBox.new(window, bkcolor: "bk_wnd_darkcolor")
  label = Dui::Label.new(window, name: "hello_label", text: "Hello, dui!",
                         valign: "center", halign: "center")
  button = Dui::Button.new(window, text: "Click Me", width: "90", height: "32",
                           halign: "center")

  button.attach_click do |_args|
    label.set_text("Hello from Ruby!")
    true
  end

  root.add_item(label)
  root.add_item(button)
  window.attach_box(root)
end

if __FILE__ == $PROGRAM_NAME
  # Initialise, create the window, show it, pump until it closes, tear down -- in one
  # call. The long form is Dui.startup; form = MainForm.new;
  # form.create_wnd("Hello"); form.post_quit_msg_when_closed(true);
  # form.show_window; Dui.run; Dui.shutdown -- worth spelling out only when something
  # has to happen between those steps.
  Dui.run_window(MainForm, title: "Hello")

  # The class-free version, if you prefer it:
  # Dui.run_window(method(:build_hello), title: "Hello")

  puts "closed cleanly"
end
