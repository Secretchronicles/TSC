# -*- coding: utf-8 -*-
#############################################################################
# mruby_tsc_build_config.rb  -  Build configuration file for mruby
#
# Copyright © 2012-2020 The TSC Contributors
#############################################################################
#
# This program is free software; you can redistribute it and/or modify
# it under the terms of the GNU General Public License as published by
# the Free Software Foundation; either version 3 of the License, or
# (at your option) any later version.
#
# You should have received a copy of the GNU General Public License
# along with this program.  If not, see <http://www.gnu.org/licenses/>.

require "shellwords"

# Absolute path to the directory this file resides in,
# independent of any PWD or invocation stuff.
THIS_DIR = File.expand_path(File.dirname(__FILE__))
# Absolute path mruby resides in
MRUBY_DIR = File.join(THIS_DIR, "..", "mruby", "mruby")

config = lambda do |conf, root|
  # The gems to build from mruby's standard collection. The binaries
  # (mruby, mirb) are not build, as well as some rather unsual parts
  # of mruby that are not needed.
  conf.gem :core => "mruby-print"
  conf.gem :core => "mruby-sprintf"
  conf.gem :core => "mruby-math"
  conf.gem :core => "mruby-time"
  conf.gem :core => "mruby-struct"
  conf.gem :core => "mruby-sleep"
  conf.gem :core => "mruby-enum-ext"
  conf.gem :core => "mruby-string-ext"
  conf.gem :core => "mruby-numeric-ext"
  conf.gem :core => "mruby-array-ext"
  conf.gem :core => "mruby-hash-ext"
  conf.gem :core => "mruby-range-ext"
  conf.gem :core => "mruby-proc-ext"
  conf.gem :core => "mruby-symbol-ext"
  conf.gem :core => "mruby-random" # replace with C++11 random-based method?
  conf.gem :core => "mruby-object-ext"
  conf.gem :core => "mruby-kernel-ext"
end

MRuby::Build.new do |conf|
  visualcpp = ENV["TSC_MRUBY_TOOLCHAIN"] == "visualcpp"
  if visualcpp
    toolchain :visualcpp
  elsif RUBY_PLATFORM !~ /freebsd/ and RUBY_PLATFORM !~ /openbsd/
    toolchain :gcc
  else
    toolchain :clang
  end

  # MRuby runs the configured tool as a shell command.
  [[conf.yacc, "TSC_MRUBY_YACC"], [conf.gperf, "TSC_MRUBY_GPERF"]].each do |tool, variable|
    path = ENV[variable]
    next if path.nil? || path.empty?
    tool.command = File::ALT_SEPARATOR ? %Q["#{path}"] : Shellwords.escape(path)
  end

  ## TSC_BUILD_TYPE comes from ProvideMRuby.cmake
  if ENV["TSC_BUILD_TYPE"] =~ /\ADebug\z/i
    enable_debug
    if visualcpp
      [conf.cc, conf.cxx].each do |compiler|
        compiler.flags = compiler.flags.flatten.reject { |flag| %w(/MD /O2).include?(flag) }
        compiler.flags += %w(/MDd /Od)
      end
    end
  end

  # Define MRB_UTF8_STRING to make mruby's String class able
  # to handle non-ascii characters properly.
  conf.cc do |cc|
    cc.defines << "MRB_UTF8_STRING"
  end

  # Build mruby and its runnable bytecode compiler for the game's macOS CPU.
  arch_flags = ENV.fetch("TSC_MAC_ARCHITECTURES", "").split(",").flat_map { |arch| ["-arch", arch] }
  [conf.cc, conf.cxx, conf.linker].each { |tool| tool.flags += arch_flags } unless arch_flags.empty?

  config.call(conf, root)
end
