# XML mode: the layout comes from dui's own theme resources.
#
# The bindings are built for pure-code mode, but XML mode rides along on the same
# machinery -- a window returns two strings and WindowBuilder does the rest.
#
#     ruby -Ilib examples/hello_xml.rb
require "dui"

class XmlForm < Dui::WindowImplBase
  def get_skin_folder
    "hello"
  end

  def get_skin_file
    "hello.xml"
  end

  def on_init_window
    # The control tree exists by the time this runs, so named controls are findable.
    find("hello_btn").attach_click do |_args|
      find("hello_label").set_text("Hello from Ruby!")
      true
    end
  end
end

if __FILE__ == $PROGRAM_NAME
  Dui.run_window(XmlForm, title: "Hello (XML)")
  puts "closed cleanly"
end
