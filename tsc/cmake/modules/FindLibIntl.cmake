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

include(FindPackageHandleStandardArgs)
find_package_handle_standard_args(LibIntl
  DEFAULT_MSG
  LIBINTL_LIBRARY
  LIBINTL_INCLUDE_DIR)

if (LibIntl_FOUND AND NOT TARGET LibIntl::LibIntl)
  add_library(LibIntl::LibIntl UNKNOWN IMPORTED)
  set_target_properties(LibIntl::LibIntl PROPERTIES
    IMPORTED_LOCATION "${LIBINTL_LIBRARY}"
    INTERFACE_INCLUDE_DIRECTORIES "${LIBINTL_INCLUDE_DIR}")
endif()

mark_as_advanced(LIBINTL_INCLUDE_DIR LIBINTL_LIBRARY)
