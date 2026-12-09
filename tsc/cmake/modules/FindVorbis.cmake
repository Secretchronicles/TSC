#############################################################################
# FindVorbis.cmake - CMake module for finding the Vorbis audio decoder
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
  pkg_check_modules(PKG_Vorbis QUIET vorbis)
endif()

find_path(Vorbis_INCLUDE_DIR vorbis/codec.h
  HINTS ${PKG_Vorbis_INCLUDE_DIRS})
find_library(Vorbis_LIBRARY vorbis
  HINTS ${PKG_Vorbis_LIBRARY_DIRS})

find_package(OGG QUIET)
find_library(Vorbis_File_LIBRARY vorbisfile HINTS ${PKG_Vorbis_LIBRARY_DIRS})
find_library(Vorbis_Encoder_LIBRARY vorbisenc HINTS ${PKG_Vorbis_LIBRARY_DIRS})

# Static libvorbis needs Ogg and the platform's separate math library.
set(_Vorbis_dependencies Ogg::ogg)
if (UNIX OR MINGW)
  list(APPEND _Vorbis_dependencies m)
endif()

include(CheckSymbolExists)

function(_vorbis_check_link result symbol header)
  set(CMAKE_TRY_COMPILE_TARGET_TYPE EXECUTABLE)
  set(CMAKE_REQUIRED_INCLUDES "${Vorbis_INCLUDE_DIR}")
  set(CMAKE_REQUIRED_LIBRARIES ${ARGN} "${Vorbis_LIBRARY}" ${_Vorbis_dependencies})
  unset(${result} CACHE)
  check_symbol_exists(${symbol} "${header}" ${result})
endfunction()

if (Vorbis_INCLUDE_DIR AND Vorbis_LIBRARY AND Vorbis_File_LIBRARY AND
    Vorbis_Encoder_LIBRARY AND OGG_FOUND)
  _vorbis_check_link(Vorbis_Core_LINKS vorbis_info_init vorbis/codec.h)
  _vorbis_check_link(Vorbis_File_LINKS ov_fopen vorbis/vorbisfile.h "${Vorbis_File_LIBRARY}")
  _vorbis_check_link(Vorbis_Encoder_LINKS vorbis_encode_init_vbr vorbis/vorbisenc.h
    "${Vorbis_Encoder_LIBRARY}")
else()
  set(Vorbis_Core_LINKS FALSE)
  set(Vorbis_File_LINKS FALSE)
  set(Vorbis_Encoder_LINKS FALSE)
endif()

include(FindPackageHandleStandardArgs)
find_package_handle_standard_args(Vorbis REQUIRED_VARS
  Vorbis_INCLUDE_DIR Vorbis_LIBRARY Vorbis_File_LIBRARY Vorbis_Encoder_LIBRARY OGG_FOUND
  Vorbis_Core_LINKS Vorbis_File_LINKS Vorbis_Encoder_LINKS
  REASON_FAILURE_MESSAGE "Use compatible Vorbis, Vorbisfile, Vorbisenc and Ogg libraries for the target.")

set(Vorbis_LIBRARIES ${Vorbis_LIBRARY})
set(Vorbis_INCLUDE_DIRS ${Vorbis_INCLUDE_DIR})

if (PKG_Vorbis_CFLAGS)
  set(Vorbis_DEFINITIONS ${PKG_Vorbis_CFLAGS})
endif()

mark_as_advanced(Vorbis_LIBRARIES Vorbis_INCLUDE_DIRS Vorbis_DEFINITIONS)


if (Vorbis_FOUND)
  if (NOT TARGET Vorbis::vorbis)
    add_library(Vorbis::vorbis UNKNOWN IMPORTED)
    set_target_properties(Vorbis::vorbis PROPERTIES
      IMPORTED_LOCATION "${Vorbis_LIBRARY}"
      INTERFACE_INCLUDE_DIRECTORIES "${Vorbis_INCLUDE_DIR}"
      INTERFACE_LINK_LIBRARIES "${_Vorbis_dependencies}")
  endif()
  if (NOT TARGET Vorbis::vorbisfile)
    add_library(Vorbis::vorbisfile UNKNOWN IMPORTED)
    set_target_properties(Vorbis::vorbisfile PROPERTIES
      IMPORTED_LOCATION "${Vorbis_File_LIBRARY}"
      INTERFACE_LINK_LIBRARIES Vorbis::vorbis)
  endif()
  if (NOT TARGET Vorbis::vorbisenc)
    add_library(Vorbis::vorbisenc UNKNOWN IMPORTED)
    set_target_properties(Vorbis::vorbisenc PROPERTIES
      IMPORTED_LOCATION "${Vorbis_Encoder_LIBRARY}"
      INTERFACE_LINK_LIBRARIES Vorbis::vorbis)
  endif()
endif()
mark_as_advanced(Vorbis_File_LIBRARY Vorbis_Encoder_LIBRARY)
