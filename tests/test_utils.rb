# Clipboard, colours, language, DPI, and the system dialogs' non-blocking parts.
require_relative "helper"

class TestUtils < Minitest::Test
  def test_clipboard_round_trip
    unless DuiTest.clipboard_supported?
      skip "dui stubs Clipboard::SetClipboardText out on X11 and Wayland (it returns false)"
    end

    DuiTest.with_window do
      assert Dui.clipboard_set_text("ruby_dui clipboard")
      assert_equal "ruby_dui clipboard", Dui.clipboard_get_text
    end
  end

  def test_colours
    DuiTest.with_window do
      colour = Dui.parse_color("#FF6B35")
      assert_equal 0xFFFF6B35, colour.argb

      Dui.add_color("ruby_dui_test_colour", "#01020304")
      assert_equal 0x01020304, Dui.color("ruby_dui_test_colour").argb

      Dui.add_color("ruby_dui_test_from_colour", colour)
      assert_equal colour.argb, Dui.color("ruby_dui_test_from_colour").argb
    end
  end

  def test_fonts_and_dpi
    DuiTest.with_window do
      assert Dui.has_font("system_12")
      refute Dui.has_font("no_such_font_xyz")
      assert_includes [true, false], Dui.is_dpi_aware
      assert_kind_of Dui::DpiAwarenessMode, Dui.dpi_awareness
    end
  end

  def test_language
    DuiTest.with_window do
      assert Dui.load_language("en_US.txt")
      assert_kind_of String, Dui.translate("DUIDLG_BTN_OK")
    end
  end

  def test_icon_registration
    DuiTest.with_window do
      icon_id = Dui.add_icon("public/filesystem/folder.svg")
      assert_kind_of Integer, icon_id
    end
  end

  def test_file_dialog_helpers_exist
    %i[open_file save_file open_files browse_folder browse_folders open_url
       show_message_box].each do |name|
      assert_respond_to Dui, name
    end
  end
end
