# The control API every control inherits: attributes, the tree, text, events.
require_relative "helper"

class TestControlApi < Minitest::Test
  def test_attributes_and_names
    DuiTest.with_window do |form|
      label = Dui::Label.new(form.root, name: "greeting", text: "before")
      assert_equal "greeting", label.name
      assert_equal "before", label.text
      assert_equal "Label", label.type

      label.text = "after"
      assert_equal "after", label.text
      assert_equal "after", label.get_text

      label.set_attribute("tooltip_text", "a hint")
      label.set_name("renamed")
      assert_equal "renamed", label.name

      # class_ is how Ruby spells the XML class attribute.
      styled = Dui::Button.new(form.root, class_: "btn_global_blue_80x30", text: "x")
      assert_equal "Button", styled.type
      assert_equal "x", styled.text
    end
  end

  def test_boolean_attributes_use_xml_spelling
    DuiTest.with_window do |form|
      control = Dui::Control.new(form.root, visible: true, mouse_enabled: false)
      assert control.is_visible
      control.set_visible(false)
      refute control.is_visible
    end
  end

  def test_tree_operations
    DuiTest.with_window do |form|
      root = form.root
      first = Dui::Label.new(root, name: "first")
      second = Dui::Label.new(root, name: "second")

      assert root.add_item(first)
      assert root.add_item(second)
      assert_equal first, form.find("first")
      assert_equal second, root.find("second")
      assert_nil root.find("missing")

      assert root.remove_item(first)
      assert_nil form.find("first")

      root.remove_all_items
      assert_nil form.find("second")
    end
  end

  def test_sizing_api
    DuiTest.with_window do |form|
      control = Dui::Control.new(form.root)
      control.set_fixed_width(Dui::UiFixedInt.new(120), true, true)
      control.set_fixed_height(Dui::UiFixedInt.new(40), true, true)
      control.set_margin(Dui::UiMargin.new(4, 4, 4, 4), true)
      control.set_padding(Dui::UiPadding.new(2, 2, 2, 2), true)
      control.set_hor_align_type(Dui::HorAlignType::Center)
      control.set_float(false)
      control.invalidate
      assert_kind_of Array, control.get_pos
      assert_equal 4, control.get_pos.size
    end
  end

  def test_clicks_run_the_handler
    DuiTest.with_window do |form|
      clicks = []
      button = Dui::Button.new(form.root, name: "btn", text: "press")
      button.attach_click do |args|
        clicks << args.event_name
        true
      end

      button.send_event("click")
      assert_equal ["kEventClick"], clicks

      # A second handler was attached; both run, and returning nil (Ruby's false)
      # merely declines the event without raising.
      button.attach_click { |_args| nil }
      button.send_event("click")
      assert_equal ["kEventClick", "kEventClick"], clicks
    end
  end

  def test_dead_object_guard
    unless DuiTest.window_destruction_supported?
      skip "dui's X11/Wayland native windows are never deleted (NativeWindow::OnFinalMessage is empty)"
    end

    DuiTest.with_window do |form|
      label = Dui::Label.new(form.root, text: "alive")
      form.root.add_item(label)
      assert_equal "alive", label.text

      form.show_window
      form.close
      Dui.set_timer(-> { Dui.quit }, 400, 1)
      Dui.run

      error = assert_raises(Dui::DeadObjectError) { label.text }
      assert_match(/destroyed/, error.message)
      assert_raises(Dui::DeadObjectError) { form.find("root") }
    end
  end

  def test_dead_object_guard_on_a_replaced_tree
    # The guard is not tied to closing the window: AttachBox replaces the control tree
    # and defers the old one's deletion to the next safe point in the message loop.
    # That covers the guard on a backend whose window destruction is not implemented
    # (X11 today), where the first test is skipped.
    #
    # Not written with DuiTest.with_window: its teardown closes the window after a run
    # has returned, and on Wayland run() has already disconnected the wl_display by
    # then. Closing from inside the loop is the supported order.
    form = DuiTest.window
    old_root = form.root
    old_label = Dui::Label.new(old_root, text: "doomed")
    old_root.add_item(old_label)

    replacement = Dui::VBox.new(form, name: "root")
    form.attach_box(replacement)
    # The deferred deletion is flushed at the top of a paint pass or message dispatch,
    # so the window has to be shown and pumped for the old tree to go away.
    form.show_window

    Dui.set_timer(-> { form.close }, 200, 1)
    Dui.set_timer(-> { Dui.quit }, 400, 1)
    Dui.run

    # Only the replaced tree is asserted: the window itself is gone by now where dui
    # destroys it, and stays alive where it does not -- the old wrappers must be dead
    # either way.
    assert_raises(Dui::DeadObjectError) { old_label.text }
    assert_raises(Dui::DeadObjectError) { old_root.name }
  end

  def test_find_returns_the_dynamic_type
    DuiTest.with_window do |form|
      inner_box = Dui::VBox.new(form.root, name: "inner")
      form.root.add_item(inner_box)
      deep_label = Dui::Label.new(inner_box, name: "deep", text: "x")
      inner_box.add_item(deep_label)

      inner = form.find("inner")
      assert_instance_of Dui::VBox, inner
      deep = form.find("deep")
      assert_instance_of Dui::Label, deep
      assert_equal "x", deep.text
    end
  end

  def test_send_event_rejects_unknown_and_hover_events
    DuiTest.with_window do |form|
      button = Dui::Button.new(form.root)
      assert_raises(ArgumentError) { button.send_event("not_an_event") }
      assert_raises(ArgumentError) { button.send_event("mouse_enter") }
      assert_raises(ArgumentError) { button.send_event("mouse_leave") }
    end
  end

  def test_wrong_types_raise_instead_of_crashing
    # Rice's own conversion for a registered-class parameter segfaults on a value of
    # the wrong type, so the generated bindings take Rice::Object and check it. This
    # is the regression test for that class of bug.
    DuiTest.with_window do |form|
      control = Dui::Control.new(form.root)

      assert_raises(TypeError) { control.set_fixed_width(:not_a_value, true, true) }
      assert_raises(TypeError) { control.set_margin(4, true) }
      assert_raises(TypeError) { control.set_hor_align_type(5) }
      assert_raises(TypeError) { form.root.add_item(42) }
      assert_raises(TypeError) { form.attach_box(42) }
      assert_raises(TypeError) { Dui::Button.new(form.root).attach_click(42) }

      # The value types accept their documented Ruby shorthands, and the correctly
      # typed calls still work.
      control.set_fixed_width(120, true, true)
      control.set_fixed_width(Dui::UiFixedInt.new(120), true, true)
      control.set_margin(Dui::UiMargin.new(4, 4, 4, 4), true)
      control.set_hor_align_type(Dui::HorAlignType::Center)
    end
  end

  def test_parent_and_window_links
    DuiTest.with_window do |form|
      box = Dui::VBox.new(form.root)
      label = Dui::Label.new(box)
      box.add_item(label)
      assert_equal box, label.get_parent
      assert_equal form, label.get_window
      # A platform without a system-provided shadow (X11, Wayland, and a non-layered
      # window elsewhere) wraps the attached root in dui's ShadowBox, so the box passed
      # to attach_box is one level below the window's root control. macOS and Windows
      # use the OS shadow and leave the attached box as the root.
      assert_nil form.root.get_parent&.get_parent,
                 "the attached root may sit in one framework wrapper, no deeper"
    end
  end
end
