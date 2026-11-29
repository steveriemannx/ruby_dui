# The generated attach_* binders, the generic attach_event, and detach.
require_relative "helper"

class TestEvents < Minitest::Test
  def test_generated_attach_binders
    DuiTest.with_window do |form|
      button = Dui::Button.new(form.root)
      states = 0
      sizes = 0
      button.attach_state_changed { |_args| states += 1; true }
      button.attach_size_changed { |_args| sizes += 1; true }

      button.send_event("state_changed")
      button.send_event("size_changed")
      assert_equal 1, states
      assert_equal 1, sizes
    end
  end

  def test_attach_event_by_name
    DuiTest.with_window do |form|
      button = Dui::Button.new(form.root)
      seen = []
      button.attach_event("click") { |args| seen << args.event_name; true }
      button.send_event("click")
      assert_equal ["kEventClick"], seen

      assert_raises(ArgumentError) { button.attach_event("bogus") { |_a| } }
    end
  end

  def test_detach_stops_the_handler
    DuiTest.with_window do |form|
      button = Dui::Button.new(form.root)
      count = 0
      id = button.attach_click { |_args| count += 1; true }

      button.send_event("click")
      assert_equal 1, count

      assert button.detach(id)
      button.send_event("click")
      assert_equal 1, count

      refute button.detach(999_999)
    end
  end

  def test_raising_handler_does_not_escape
    DuiTest.with_window do |form|
      button = Dui::Button.new(form.root)
      ran = 0
      button.attach_click { |_args| ran += 1; raise "boom" }
      button.send_event("click")
      assert_equal 1, ran

      # dui's dispatcher must still be alive afterwards.
      button.attach_click { |_args| ran += 1; true }
      button.send_event("click")
      assert_equal 2, ran
    end
  end

  def test_class_specific_events
    # CheckBox, HyperLink and Combo each declare Attach* binders of their own; those
    # are generated per class rather than shared from Control.
    DuiTest.with_window do |form|
      check = Dui::CheckBox.new(form.root)
      selects = 0
      checks = 0
      check.attach_select { |_args| selects += 1; true }
      check.attach_check { |_args| checks += 1; true }
      check.send_event("select")
      check.send_event("check")
      assert_equal 1, selects
      assert_equal 1, checks

      link = Dui::HyperLink.new(form.root, text: "https://example.com")
      link_clicks = 0
      link.attach_link_click { |_args| link_clicks += 1; true }
      link.send_event("link_click")
      assert_equal 1, link_clicks
    end
  end

  def test_event_args
    DuiTest.with_window do |form|
      button = Dui::Button.new(form.root)
      received = nil
      button.attach_click { |args| received = args; true }
      button.send_event("click")

      refute_nil received
      assert_instance_of Dui::EventArgs, received
      assert_equal "kEventClick", received.event_name
      assert_equal Dui::EventType::Click, received.event_type
      assert_kind_of Array, received.pt_mouse
      assert_includes received.inspect, "kEventClick"
    end
  end
end
