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

# Test the public function call because some headers define gettext as a macro.
function(_libintl_check_link)
  set(CMAKE_TRY_COMPILE_TARGET_TYPE EXECUTABLE)
  set(_dependencies)
  if (_LibIntl_static)
    # Static gettext can leave iconv references for the final executable.
    if (NOT TARGET Iconv::Iconv)
      find_package(Iconv QUIET)
    endif()
    if (TARGET Iconv::Iconv)
      list(APPEND _dependencies Iconv::Iconv)
    endif()
    if (APPLE)
      list(APPEND _dependencies "${LIBINTL_COREFOUNDATION_LIBRARY}")
    endif()
  endif()

  set(CMAKE_REQUIRED_INCLUDES "${LIBINTL_INCLUDE_DIR}")
  set(CMAKE_REQUIRED_LIBRARIES "${LIBINTL_LIBRARY}" ${_dependencies})
  set(_source [=[
    #include <libintl.h>
    #include <stdio.h>
    int main(int argc, char **argv) {
      return puts(gettext(argc == 1 ? "TSC probe" : argv[1])) < 0;
    }
  ]=])
  unset(LibIntl_LINKS CACHE)
  if (CMAKE_C_COMPILER_LOADED)
    include(CheckCSourceCompiles)
    check_c_source_compiles("${_source}" LibIntl_LINKS)
  else()
    include(CheckCXXSourceCompiles)
    check_cxx_source_compiles("${_source}" LibIntl_LINKS)
  endif()
  set(_LibIntl_dependencies "${_dependencies}" PARENT_SCOPE)
endfunction()

if (LIBINTL_INCLUDE_DIR AND LIBINTL_LIBRARY AND
    (NOT _LibIntl_platform_requirements OR LIBINTL_COREFOUNDATION_LIBRARY))
  _libintl_check_link()
else()
  set(LibIntl_LINKS FALSE)
endif()

include(FindPackageHandleStandardArgs)
find_package_handle_standard_args(LibIntl REQUIRED_VARS
  LIBINTL_LIBRARY LIBINTL_INCLUDE_DIR ${_LibIntl_platform_requirements} LibIntl_LINKS
  REASON_FAILURE_MESSAGE "Use compatible libintl and iconv libraries for the target.")

if (LibIntl_FOUND AND NOT TARGET LibIntl::LibIntl)
  add_library(LibIntl::LibIntl UNKNOWN IMPORTED)
  set_target_properties(LibIntl::LibIntl PROPERTIES
    IMPORTED_LOCATION "${LIBINTL_LIBRARY}"
    INTERFACE_INCLUDE_DIRECTORIES "${LIBINTL_INCLUDE_DIR}"
    INTERFACE_LINK_LIBRARIES "${_LibIntl_dependencies}")
endif()

mark_as_advanced(LIBINTL_INCLUDE_DIR LIBINTL_LIBRARY LIBINTL_COREFOUNDATION_LIBRARY)
