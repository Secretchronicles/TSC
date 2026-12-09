#############################################################################
# FindOGG.cmake - CMake module for finding the OGG audio decoder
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
  pkg_check_modules(PKG_OGG QUIET ogg)
endif()

find_path(OGG_INCLUDE_DIR ogg/ogg.h
  HINTS ${PKG_OGG_INCLUDE_DIRS})
find_library(OGG_LIBRARY
  NAMES ogg OGG
  HINTS ${PKG_OGG_LIBRARY_DIRS})

include(CheckSymbolExists)

# A library found by path can still belong to a different architecture.
function(_ogg_check_link result)
  set(CMAKE_TRY_COMPILE_TARGET_TYPE EXECUTABLE)
  set(CMAKE_REQUIRED_INCLUDES "${OGG_INCLUDE_DIR}")
  set(CMAKE_REQUIRED_LIBRARIES "${OGG_LIBRARY}")
  unset(${result} CACHE)
  check_symbol_exists(ogg_sync_init "ogg/ogg.h" ${result})
endfunction()

if (OGG_INCLUDE_DIR AND OGG_LIBRARY)
  _ogg_check_link(OGG_LINKS)
else()
  set(OGG_LINKS FALSE)
endif()

include(FindPackageHandleStandardArgs)
find_package_handle_standard_args(OGG
  REQUIRED_VARS OGG_INCLUDE_DIR OGG_LIBRARY OGG_LINKS
  REASON_FAILURE_MESSAGE "Use libogg headers and a library for the target architecture.")

set(OGG_LIBRARIES ${OGG_LIBRARY})
set(OGG_INCLUDE_DIRS ${OGG_INCLUDE_DIR})

if (PKG_OGG_CFLAGS)
  set(OGG_DEFINITIONS ${PKG_OGG_CFLAGS})
endif()

mark_as_advanced(OGG_LIBRARIES OGG_INCLUDE_DIRS OGG_DEFINITIONS)


if (OGG_FOUND AND NOT TARGET Ogg::ogg)
  add_library(Ogg::ogg UNKNOWN IMPORTED)
  set_target_properties(Ogg::ogg PROPERTIES
    IMPORTED_LOCATION "${OGG_LIBRARY}"
    INTERFACE_INCLUDE_DIRECTORIES "${OGG_INCLUDE_DIR}")
endif()
