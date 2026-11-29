# Decoding an image, and the bitmap that comes out.
require_relative "helper"

class TestImage < Minitest::Test
  def resource_png
    path = File.join(Dui.default_resource_dir, "themes/windows11/dpi_aware/autumn.png")
    skip "theme image not present" unless File.file?(path)
    path
  end

  def test_decode_from_path
    DuiTest.with_window do
      bitmap = Dui.decode_image(path: resource_png)
      assert_operator bitmap.width, :>, 0
      assert_operator bitmap.height, :>, 0
      assert_equal bitmap.width * bitmap.height * 4, bitmap.pixels.bytesize
      assert_equal [bitmap.width, bitmap.height], bitmap.size
      assert_includes bitmap.inspect, "IBitmap"
    end
  end

  def test_decode_from_data
    DuiTest.with_window do
      bitmap = Dui.decode_image(data: File.binread(resource_png))
      assert_operator bitmap.width, :>, 0
      assert_operator bitmap.height, :>, 0
    end
  end

  def test_clone
    DuiTest.with_window do
      bitmap = Dui.decode_image(path: resource_png)
      copy = bitmap.clone
      assert_equal bitmap.width, copy.width
      assert_equal bitmap.pixels.bytesize, copy.pixels.bytesize
      refute_same bitmap, copy
    end
  end

  def test_bad_arguments
    DuiTest.with_window do
      assert_raises(ArgumentError) { Dui.decode_image }
      assert_raises(ArgumentError) { Dui.decode_image(path: resource_png, data: "x") }
      assert_raises(RuntimeError) { Dui.decode_image(data: "not an image") }
    end
  end
end
