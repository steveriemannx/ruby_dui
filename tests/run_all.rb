#!/usr/bin/env ruby
# Run every test file, each in its own process.
#
# A process gets one dui application -- shutdown is terminal -- so the files cannot share
# one interpreter. Forks would be cheaper than spawns, but a window opened in a forked
# child after the parent has touched AppKit is exactly the kind of thing macOS does not
# tolerate, so each file gets a fresh ruby.
require "rbconfig"

root = File.expand_path("..", __dir__)
ruby = RbConfig.ruby
files = Dir[File.join(__dir__, "test_*.rb")].sort

failures = []

files.each do |file|
  puts "\n== #{File.basename(file)}"
  started = Process.clock_gettime(Process::CLOCK_MONOTONIC)
  ok = system(ruby, "-I", File.join(root, "lib"), file)
  elapsed = Process.clock_gettime(Process::CLOCK_MONOTONIC) - started
  status = ok ? "ok" : "FAILED"
  puts "-- #{File.basename(file)}: #{status} (#{format('%.1f', elapsed)}s)"
  failures << File.basename(file) unless ok
end

puts
if failures.empty?
  puts "all #{files.size} test files passed"
  exit 0
end

puts "#{failures.size} test file(s) failed: #{failures.join(', ')}"
exit 1
