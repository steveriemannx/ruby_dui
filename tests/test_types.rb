# The value types and enums every other binding's signatures are written in terms of.
require_relative "helper"

class TestTypes < Minitest::Test
  def test_quad_types
    rect = Dui::UiRect.new(1, 2, 3, 4)
    assert_equal [1, 2, 3, 4], [rect.left, rect.top, rect.right, rect.bottom]
    assert_equal rect, Dui::UiRect.new(1, 2, 3, 4)
    refute_equal rect, Dui::UiRect.new(0, 2, 3, 4)
    assert_includes rect.inspect, "UiRect"

    margin = Dui::UiMargin.new(5, 6, 7, 8)
    assert_equal 5, margin.left
    padding = Dui::UiPadding.new(9, 10, 11, 12)
    assert_equal 12, padding.bottom
  end

  def test_size_and_point
    size = Dui::UiSize.new(640, 480)
    assert_equal 640, size.cx
    assert_equal 480, size.cy
    point = Dui::UiPoint.new(12, 34)
    assert_equal 12, point.x
    assert_equal point, Dui::UiPoint.new(12, 34)
  end

  def test_colour
    colour = Dui::UiColor.new(0xFF6B35)
    assert_equal 0xFF6B35, colour.argb
    refute colour.is_empty
    assert_equal Dui::UiColor.new(0xFF6B35), colour
    opaque = Dui::UiColor.from_rgb(0x11, 0x22, 0x33)
    assert_equal 0xFF112233, opaque.argb
    assert_includes colour.inspect, "UiColor"
  end

  def test_font
    font = Dui::UiFont.new
    font.font_name = "Arial"
    font.font_size = 14
    font.bold = true
    assert_equal "Arial", font.font_name
    assert_equal 14, font.font_size
    assert font.bold
  end

  def test_fixed_and_estimated_dimensions
    fixed = Dui::UiFixedInt.new(100)
    assert_equal 100, fixed.value
    assert_equal Dui::UiFixedIntType::Int32, fixed.type

    estimate = Dui::UiEstInt.new(50)
    assert estimate.is_int32
    assert_equal 50, estimate.get_int32

    estimate.set_stretch_percent(25)
    assert estimate.is_stretch
    assert_equal 25, estimate.get_stretch_percent
  end

  def test_alignment_and_layout_enums
    assert_equal Dui::HorAlignType::Center, Dui::HorAlignType::Center
    refute_equal Dui::HorAlignType::Left, Dui::HorAlignType::Right
    assert_equal Dui::LayoutType::V, Dui::LayoutType::V
    assert_equal Dui::CursorType::Hand, Dui::CursorType::Hand
  end

  def test_event_type
    assert_equal "Click", Dui::EventType::Click.to_s
    assert Dui::EventType::Click
    assert_equal Dui::EventType::Click, Dui::EventType::Click
    # dui's event-name table and the enum must agree; send_event goes through it.
    assert_equal Dui::EventType::Click,
                 Dui::EventType.const_get("Click")
  end

  def test_file_path
    path = Dui::FilePath.new("/tmp/dui-example.txt")
    assert_equal "/tmp/dui-example.txt", path.to_string
    assert_equal "dui-example.txt", path.file_name
    assert_equal ".txt", path.file_extension
    assert_equal "/tmp", path.parent_path
    assert path.is_absolute_path
    refute path.is_relative_path
    assert_equal path, Dui::FilePath.new("/tmp/dui-example.txt")
  end
end
