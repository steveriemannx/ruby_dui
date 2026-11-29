# The checked-in bindings exist for every supported target platform.
#
# Generation is verified against dui's headers by ctest's drift check (which runs
# --all --check); this is the cheap structural guard that the shipped directories are
# present and actually different where dui's headers are different.
require "minitest/autorun"

class TestPlatforms < Minitest::Test
  ROOT = File.expand_path("..", __dir__)
  PLATFORMS = %w[macos windows linux-x11 linux-wayland freebsd-x11 freebsd-wayland].freeze
  GENERATED_FILES = {
    "register_all.inc" => "RegisterGeneratedControls",
    "bind_events.h" => "BindControlEvents",
    "bind_event_type.h" => "BindEventType",
    "bind_hand_registered_methods.h" => "BindControlOwnMethods",
    "base_asserts.h" => "static_assert"
  }.freeze

  def generated_dir(platform)
    File.join(ROOT, "ext", "gen", platform)
  end

  def test_every_supported_platform_has_a_binding_directory
    PLATFORMS.each do |platform|
      dir = generated_dir(platform)
      assert File.directory?(dir), "missing generated directory for #{platform}"

      chunks = Dir[File.join(dir, "bind_generated_*.cpp")].sort
      refute_empty chunks, "#{platform}: no generated chunks"
      assert_equal 5, chunks.length, "#{platform}: expected 5 chunks"

      GENERATED_FILES.each do |name, marker|
        path = File.join(dir, name)
        assert File.file?(path), "#{platform}: missing #{name}"
        assert_includes File.read(path), marker, "#{platform}: #{name} looks empty"
      end
    end
  end

  def test_windows_and_macos_bindings_differ_where_the_headers_do
    # RichEdit is the clearest case: dui gives it a Windows implementation and a native
    # one, with different members. If the two directories were identical, the platform
    # parsing would not be reaching the backend guards.
    windows = File.read(File.join(generated_dir("windows"), "bind_generated_02.cpp"))
    macos = File.read(File.join(generated_dir("macos"), "bind_generated_02.cpp"))
    refute_equal windows, macos
  end

  def test_every_chunk_declares_its_platform_independent_entry_point
    PLATFORMS.each do |platform|
      Dir[File.join(generated_dir(platform), "bind_generated_*.cpp")].each do |path|
        source = File.read(path)
        assert_includes source, "void RegisterGeneratedChunk"
        assert_includes source, "namespace dui_ruby"
      end
    end
  end
end
