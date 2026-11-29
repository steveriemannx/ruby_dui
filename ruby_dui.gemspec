# frozen_string_literal: true

Gem::Specification.new do |spec|
  spec.name = "ruby_dui"
  # Kept in step with the native module's VERSION constant by hand; the extension is
  # not built yet when a gemspec is evaluated.
  spec.version = "0.1.0"
  spec.authors = ["steveriemannx"]
  spec.summary = "Ruby bindings for dui, the Skia-rendered C++ UI library"
  spec.description = "Build dui's control tree from Ruby and attach Ruby callables " \
                     "as event handlers. Generated bindings cover every class dui's " \
                     "control factory builds."
  spec.homepage = "https://github.com/rhett-lee/dui"
  spec.license = "MIT"
  spec.required_ruby_version = ">= 3.1"

  spec.files = Dir[
    "LICENSE", "README.md", "CMakeLists.txt",
    "ext/**/*.{cpp,h,inc}", "ext/extconf.rb", "lib/**/*.rb",
    "lib/dui/resources/**/*", "docs/**/*.md",
    "tools/*.rb", "tests/**/*.rb", "examples/**/*.rb"
  ]
  spec.require_paths = ["lib"]
  # extconf.rb writes a Makefile that drives CMake; dui itself must be installed in a
  # prefix (see README's Build section).
  spec.extensions = ["ext/extconf.rb"]

  spec.add_dependency "rice", "~> 4.0"
end
