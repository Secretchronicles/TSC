#############################################################################
# FindSpeechDispatcher.cmake - Find the Speech Dispatcher client library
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

find_package(PkgConfig QUIET)
if (PkgConfig_FOUND)
  pkg_check_modules(PC_SpeechDispatcher QUIET IMPORTED_TARGET speech-dispatcher)
endif()

if (TARGET PkgConfig::PC_SpeechDispatcher)
  set(SpeechDispatcher_FOUND TRUE)
  if (NOT TARGET SpeechDispatcher::SpeechDispatcher)
    add_library(SpeechDispatcher::SpeechDispatcher INTERFACE IMPORTED)
    set_property(TARGET SpeechDispatcher::SpeechDispatcher PROPERTY
      INTERFACE_LINK_LIBRARIES PkgConfig::PC_SpeechDispatcher)
  endif()
  return()
endif()

find_path(SpeechDispatcher_INCLUDE_DIR libspeechd.h
  PATH_SUFFIXES speech-dispatcher)
find_library(SpeechDispatcher_LIBRARY NAMES speechd)

include(FindPackageHandleStandardArgs)
find_package_handle_standard_args(SpeechDispatcher
  REQUIRED_VARS SpeechDispatcher_INCLUDE_DIR SpeechDispatcher_LIBRARY)

if (SpeechDispatcher_FOUND AND NOT TARGET SpeechDispatcher::SpeechDispatcher)
  add_library(SpeechDispatcher::SpeechDispatcher UNKNOWN IMPORTED)
  set_target_properties(SpeechDispatcher::SpeechDispatcher PROPERTIES
    IMPORTED_LOCATION "${SpeechDispatcher_LIBRARY}"
    INTERFACE_INCLUDE_DIRECTORIES "${SpeechDispatcher_INCLUDE_DIR}")
endif()

mark_as_advanced(SpeechDispatcher_INCLUDE_DIR SpeechDispatcher_LIBRARY)
