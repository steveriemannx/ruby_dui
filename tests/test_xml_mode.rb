# XML mode: a layout loaded from dui's theme resources.
#
# The bindings were built for code mode, and XML mode rides along on the same machinery
# -- a window returns two strings and WindowBuilder does the rest. This pins that down,
# because "it should work" is not the same as "it was tried".
require_relative "helper"

class XmlForm < Dui::WindowImplBase
  attr_reader :clicks

  def get_skin_folder
    "hello"
  end

  def get_skin_file
    "hello.xml"
  end

  def on_init_window
    @clicks = 0
    button = find("hello_btn")
    button.attach_click do |_args|
      @clicks += 1
      find("hello_label").set_text("clicked")
      true
    end
  end
end

class TestXmlMode < Minitest::Test
  def test_xml_layout_is_parsed_into_controls
    DuiTest.ensure_started

    form = XmlForm.new
    assert form.create_wnd("xml mode")
    form.post_quit_msg_when_closed(false)
    form.show_window

    label = form.find("hello_label")
    button = form.find("hello_btn")

    refute_nil label, "the XML should have produced hello_label"
    refute_nil button, "the XML should have produced hello_btn"
    assert_equal "Hello, dui!", label.text
    assert_instance_of Dui::Label, label

    button.send_event("click")
    assert_equal "clicked", label.text
    assert_equal 1, form.clicks

    form.close
    Dui.set_timer(-> { Dui.quit }, 150, 1)
    Dui.run
  ensure
    DuiTest.dispose(form)
  end
end
