# Conformance across every generated control class.
#
# The bindings for ~113 classes are produced by a generator, so the failure mode worth
# guarding against is a class registered under the wrong name, deriving from the wrong
# base, or missing from the module entirely -- all of which stay invisible until someone
# happens to use that one control.
#
# The check is a single property, applied to every class: the Ruby type name, the dui
# class string from #type, and the factory name are all the same string. dui keeps those
# in agreement by construction, so any disagreement is a binding bug.
require_relative "helper"

class TestConformance < Minitest::Test
  def test_every_registered_control_constructs_and_agrees
    DuiTest.with_window do |form|
      root = form.root
      expected = Dui.registered_types

      assert_operator expected.size, :>=, 100, "expected dui's full control list"

      instances = {}
      expected.each do |name|
        klass = Dui.control_types.fetch(name)
        instance = klass.new(root)
        instances[name] = instance

        assert_equal name, instance.type, "#{name}: GetType() disagrees with the class name"
        assert_equal name, instance.class.name.split("::").last,
                     "#{name}: Ruby class is #{instance.class}"
        assert_kind_of Dui::Control, instance
        assert_equal klass, Dui.create_by_name(name, root).class
      end

      # Nothing outside the registry should be a control class.
      built = Dui.control_types.keys.sort
      assert_equal expected.sort, built
    end
  end

  def test_class_hierarchy_follows_dui
    DuiTest.with_window do |form|
      root = form.root
      relations = {
        Dui::VBox => Dui::Box,
        Dui::HBox => Dui::Box,
        Dui::Label => Dui::Control,
        Dui::Button => Dui::Label,
        Dui::TreeView => Dui::ScrollBox,
        Dui::ScrollBox => Dui::Box,
        Dui::Combo => Dui::Box,
      }
      relations.each do |derived, base|
        assert_operator derived, :<, base, "#{derived} should derive from #{base}"
        instance = derived.new(root)
        assert_kind_of base, instance
      end
    end
  end

  def test_unknown_type_raises
    DuiTest.with_window do |form|
      error = assert_raises(KeyError) { Dui.create_by_name("NotAControl", form.root) }
      assert_includes error.message, "NotAControl"
    end
  end
end
