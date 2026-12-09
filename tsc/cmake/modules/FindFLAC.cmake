#############################################################################
# FindFLAC.cmake - CMake module for finding the FLAC audio decoder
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
  pkg_check_modules(PKG_FLAC QUIET flac)
endif()

find_path(FLAC_INCLUDE_DIR FLAC/all.h
  HINTS ${PKG_FLAC_INCLUDE_DIRS})
find_library(FLAC_LIBRARY
  NAMES flac FLAC
  HINTS ${PKG_FLAC_LIBRARY_DIRS})

# Static FLAC can require Ogg at link time. On Windows, distinguish an
# import library from a static archive by linking with the installed headers.
function(_flac_check_link result)
  set(CMAKE_TRY_COMPILE_TARGET_TYPE EXECUTABLE)
  set(CMAKE_REQUIRED_INCLUDES "${FLAC_INCLUDE_DIR}")
  set(CMAKE_REQUIRED_LIBRARIES "${FLAC_LIBRARY}")
  set(CMAKE_REQUIRED_DEFINITIONS ${ARGN})
  if (TARGET Ogg::ogg)
    list(APPEND CMAKE_REQUIRED_LIBRARIES Ogg::ogg)
  endif()
  unset(${result} CACHE)
  check_cxx_source_compiles([=[
    #include <FLAC/stream_decoder.h>
    int main() {
      FLAC__StreamDecoder* decoder = FLAC__stream_decoder_new();
      FLAC__stream_decoder_delete(decoder);
      return 0;
    }
  ]=] ${result})
endfunction()

set(_FLAC_linkable TRUE)
set(_FLAC_no_dll FALSE)
if (FLAC_INCLUDE_DIR AND FLAC_LIBRARY)
  find_package(OGG QUIET)
  include(CheckCXXSourceCompiles)
  _flac_check_link(FLAC_LINKS_NORMALLY)
  set(_FLAC_linkable "${FLAC_LINKS_NORMALLY}")
  if (WIN32 AND NOT _FLAC_linkable)
    _flac_check_link(FLAC_LINKS_WITHOUT_DLL -DFLAC__NO_DLL)
    set(_FLAC_linkable "${FLAC_LINKS_WITHOUT_DLL}")
    set(_FLAC_no_dll "${FLAC_LINKS_WITHOUT_DLL}")
  endif()
endif()

include(FindPackageHandleStandardArgs)
find_package_handle_standard_args(FLAC
  REQUIRED_VARS FLAC_INCLUDE_DIR FLAC_LIBRARY _FLAC_linkable
  REASON_FAILURE_MESSAGE "Use FLAC headers and a library for the target architecture. If FLAC was built with Ogg support, also install libogg and its headers.")

set(FLAC_LIBRARIES ${FLAC_LIBRARY})
set(FLAC_INCLUDE_DIRS ${FLAC_INCLUDE_DIR})

set(FLAC_DEFINITIONS ${PKG_FLAC_CFLAGS})
if (_FLAC_no_dll)
  list(APPEND FLAC_DEFINITIONS -DFLAC__NO_DLL)
endif()

mark_as_advanced(FLAC_LIBRARIES FLAC_INCLUDE_DIRS FLAC_DEFINITIONS)

if (FLAC_FOUND AND NOT TARGET FLAC::FLAC)
  add_library(FLAC::FLAC UNKNOWN IMPORTED)
  set_target_properties(FLAC::FLAC PROPERTIES
    IMPORTED_LOCATION "${FLAC_LIBRARY}"
    INTERFACE_INCLUDE_DIRECTORIES "${FLAC_INCLUDE_DIR}")
  if (TARGET Ogg::ogg)
    set_property(TARGET FLAC::FLAC APPEND PROPERTY INTERFACE_LINK_LIBRARIES Ogg::ogg)
  endif()
  if (_FLAC_no_dll)
    set_property(TARGET FLAC::FLAC APPEND PROPERTY INTERFACE_COMPILE_DEFINITIONS FLAC__NO_DLL)
  endif()
endif()
