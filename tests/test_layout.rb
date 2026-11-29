# The layout objects and the container-side handover.
require_relative "helper"

class TestLayout < Minitest::Test
  def test_layout_queries
    DuiTest.with_window do |form|
      layout = form.root.get_layout
      refute_nil layout
      assert_equal Dui::LayoutType::V, layout.layout_type
      assert layout.is_v_layout
      refute layout.is_h_layout
      assert_equal form.root, layout.get_owner
    end
  end

  def test_layout_construction_and_handover
    DuiTest.with_window do |form|
      horizontal = Dui::HLayout.new
      assert horizontal.is_h_layout
      refute horizontal.is_v_layout
      assert_nil horizontal.get_owner

      previous = form.root.reset_layout(horizontal)
      refute_nil previous
      assert_equal form.root, form.root.get_layout.get_owner

      # The replaced layout is the caller's again; releasing it is what free_layout is
      # for, and a stale wrapper must fail loudly rather than reach into freed memory.
      form.root.free_layout(previous)
      assert_raises(Dui::DeadObjectError) { previous.layout_type }
    end
  end

  def test_concrete_layout_types
    DuiTest.with_window do |form|
      [Dui::VLayout, Dui::HLayout, Dui::VFlowLayout, Dui::HFlowLayout,
       Dui::VTileLayout, Dui::HTileLayout, Dui::GridLayout].each do |klass|
        layout = klass.new
        assert_nil layout.get_owner
        assert_kind_of Dui::Layout, layout
      end
    end
  end

  def test_layout_attributes
    DuiTest.with_window do |form|
      layout = form.root.get_layout
      layout.set_child_margin(6)
      layout.set_child_margin_x(4)
      layout.set_child_margin_y(2)
      assert_equal 4, layout.get_child_margin_x
      assert_equal 2, layout.get_child_margin_y
      layout.set_child_halign(Dui::HorAlignType::Center)
    end
  end
end
