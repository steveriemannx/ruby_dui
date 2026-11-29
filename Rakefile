# frozen_string_literal: true

# The extension is built with CMake rather than extconf.rb: dui is consumed through its
# installed CMake package, which is what reconstructs the Skia/framework link closure.
# Ruby is found by the interpreter that runs this Rakefile.
require "fileutils"
require "rbconfig"

ROOT = __dir__
BUILD_DIR = File.join(ROOT, "build")
GEM_HOME = ENV["GEM_HOME"] || File.join(ROOT, ".gems")

def run(*command, env: {})
  puts command.join(" ")
  system(env, *command, chdir: ROOT) || abort("command failed: #{command.join(' ')}")
end

desc "Build the native extension"
task :compile do
  run("cmake", "-S", ROOT, "-B", BUILD_DIR, "-DCMAKE_BUILD_TYPE=Release",
      "-DRUBY_EXECUTABLE=#{RbConfig.ruby}",
      env: { "GEM_HOME" => GEM_HOME })
  run("cmake", "--build", BUILD_DIR, "--parallel",
      env: { "GEM_HOME" => GEM_HOME })
end

desc "Run the test suite"
task :test => :compile do
  run(RbConfig.ruby, File.join(ROOT, "tests", "run_all.rb"))
end

desc "Regenerate the bindings for every supported platform"
task :generate do
  dui_src = ENV["DUI_ROOT"] || File.expand_path("../dui", ROOT)
  run(RbConfig.ruby, File.join(ROOT, "tools", "gen_bindings.rb"),
      "--dui-src", dui_src, "--out", File.join(ROOT, "ext", "gen"), "--all")
end

desc "Check the checked-in bindings match dui's current headers"
task :check do
  dui_src = ENV["DUI_ROOT"] || File.expand_path("../dui", ROOT)
  run(RbConfig.ruby, File.join(ROOT, "tools", "gen_bindings.rb"),
      "--dui-src", dui_src, "--out", File.join(ROOT, "ext", "gen"), "--all", "--check")
end

desc "Build the gem (the extension is compiled again at install time)"
task :gem => :check do
  run("gem", "build", "ruby_dui.gemspec",
      env: { "GEM_HOME" => GEM_HOME })
end

desc "Remove build artifacts"
task :clean do
  FileUtils.rm_rf(BUILD_DIR)
end

task default: :test
