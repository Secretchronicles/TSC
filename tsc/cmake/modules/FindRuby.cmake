#############################################################################
# FindRuby.cmake - CMake module for finding Ruby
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
##
# This file exists because CMake's provided FindRuby.cmake wants to
# find the ruby embedding library, which is not what we want here
# at all. We only want the Ruby interpreter for our build scripts.
# Note: This has nothing to do with mruby!!

# Accept the legacy spelling while honoring the current CMake input first.
if (NOT Ruby_EXECUTABLE AND RUBY_EXECUTABLE)
  set(Ruby_EXECUTABLE "${RUBY_EXECUTABLE}")
endif()
find_program(Ruby_EXECUTABLE NAMES ruby)
if (NOT EXISTS "${Ruby_EXECUTABLE}" OR IS_DIRECTORY "${Ruby_EXECUTABLE}")
  set(Ruby_EXECUTABLE Ruby_EXECUTABLE-NOTFOUND)
endif()
set(RUBY_EXECUTABLE "${Ruby_EXECUTABLE}")

include(FindPackageHandleStandardArgs)
find_package_handle_standard_args(Ruby REQUIRED_VARS Ruby_EXECUTABLE)
mark_as_advanced(Ruby_EXECUTABLE RUBY_EXECUTABLE)
