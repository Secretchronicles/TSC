#############################################################################
# FindLibIntl.cmake - CMake module for finding LibIntl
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
  pkg_check_modules(PC_LibIntl QUIET libintl)
endif()

find_path(LIBINTL_INCLUDE_DIR libintl.h HINTS ${PC_LibIntl_INCLUDE_DIRS})
find_library(LIBINTL_LIBRARY NAMES intl libintl HINTS ${PC_LibIntl_LIBRARY_DIRS})
set(LIBINTL_LIBRARIES ${LIBINTL_LIBRARY})
set(LIBINTL_INCLUDE_DIRS ${LIBINTL_INCLUDE_DIR})

set(_LibIntl_static FALSE)
set(_LibIntl_platform_requirements)
if (LIBINTL_LIBRARY MATCHES "\\.(a|lib)$" AND NOT LIBINTL_LIBRARY MATCHES "\\.dll\\.a$")
  set(_LibIntl_static TRUE)
  if (APPLE)
    # Gettext queries the preferred languages and locale through CoreFoundation.
    find_library(LIBINTL_COREFOUNDATION_LIBRARY CoreFoundation)
    list(APPEND _LibIntl_platform_requirements LIBINTL_COREFOUNDATION_LIBRARY)
  endif()
endif()

include(FindPackageHandleStandardArgs)
find_package_handle_standard_args(LibIntl REQUIRED_VARS
  LIBINTL_LIBRARY LIBINTL_INCLUDE_DIR ${_LibIntl_platform_requirements})

if (LibIntl_FOUND AND NOT TARGET LibIntl::LibIntl)
  add_library(LibIntl::LibIntl UNKNOWN IMPORTED)
  set_target_properties(LibIntl::LibIntl PROPERTIES
    IMPORTED_LOCATION "${LIBINTL_LIBRARY}"
    INTERFACE_INCLUDE_DIRECTORIES "${LIBINTL_INCLUDE_DIR}")

  if (_LibIntl_static)
    # Static gettext can leave iconv references for the final executable.
    if (NOT TARGET Iconv::Iconv)
      find_package(Iconv QUIET)
    endif()
    if (TARGET Iconv::Iconv)
      set_property(TARGET LibIntl::LibIntl APPEND PROPERTY INTERFACE_LINK_LIBRARIES Iconv::Iconv)
    endif()
    if (APPLE)
      set_property(TARGET LibIntl::LibIntl APPEND PROPERTY INTERFACE_LINK_LIBRARIES
        "${LIBINTL_COREFOUNDATION_LIBRARY}")
    endif()
  endif()
endif()

mark_as_advanced(LIBINTL_INCLUDE_DIR LIBINTL_LIBRARY LIBINTL_COREFOUNDATION_LIBRARY)
