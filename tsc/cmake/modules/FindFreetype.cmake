#.rst:
# FindFreetype
# ------------
#
# Locate FreeType library
#
# This module defines
#
# ::
#
#   FREETYPE_LIBRARIES, the library to link against
#   FREETYPE_FOUND, if false, do not try to link to FREETYPE
#   FREETYPE_INCLUDE_DIRS, where to find headers.
#   FREETYPE_VERSION_STRING, the version of freetype found (since CMake 2.8.8)
#   This is the concatenation of the paths:
#   FREETYPE_INCLUDE_DIR_ft2build
#   FREETYPE_INCLUDE_DIR_freetype2
#
#
#
# $FREETYPE_DIR is an environment variable that would correspond to the
# ./configure --prefix=$FREETYPE_DIR used in building FREETYPE.

#=============================================================================
# Copyright 2007-2009 Kitware, Inc.
#
# Distributed under the OSI-approved BSD License (the "License");
# see accompanying file Copyright.txt for details.
#
# This software is distributed WITHOUT ANY WARRANTY; without even the
# implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
# See the License for more information.
#=============================================================================
# (To distribute this file outside of CMake, substitute the full
#  License text for the above reference.)

# Created by Eric Wing.
# Modifications by Alexander Neundorf.
# This file has been renamed to "FindFreetype.cmake" instead of the correct
# "FindFreeType.cmake" in order to be compatible with the one from KDE4, Alex.
#
# Moficiations by TSC team so it finds MXE’s freetype.

# Ugh, FreeType seems to use some #include trickery which
# makes this harder than it should be. It looks like they
# put ft2build.h in a common/easier-to-find location which
# then contains a #include to a more specific header in a
# more specific location (#include <freetype/config/ftheader.h>).
# Then from there, they need to set a bunch of #define's
# so you can do something like:
# #include FT_FREETYPE_H
# Unfortunately, using CMake's mechanisms like include_directories()
# wants explicit full paths and this trickery doesn't work too well.
# I'm going to attempt to cut out the middleman and hope
# everything still works.
find_library(FREETYPE_LIBRARY
  NAMES freetype libfreetype freetype219
  HINTS
    ENV FREETYPE_DIR
  PATH_SUFFIXES lib
  PATHS
    /usr/X11R6
    /usr/local/X11R6
    /usr/local/X11
    /usr/freeware
    ENV GTKMM_BASEPATH
    [HKEY_CURRENT_USER\\SOFTWARE\\gtkmm\\2.4;Path]
    [HKEY_LOCAL_MACHINE\\SOFTWARE\\gtkmm\\2.4;Path]
)

# The installed options header describes the selected library's build.
# Prefer that installation before searching split include packages.
if (FREETYPE_LIBRARY)
  get_filename_component(_freetype_library_dir "${FREETYPE_LIBRARY}" DIRECTORY)
  set(_freetype_include_candidates
    "${_freetype_library_dir}/../include" "${_freetype_library_dir}/../../include")
  find_path(FREETYPE_INCLUDE_DIR_ft2build ft2build.h
    PATHS ${_freetype_include_candidates} PATH_SUFFIXES freetype2 NO_DEFAULT_PATH)
  find_path(FREETYPE_INCLUDE_DIR_freetype2 NAMES freetype/config/ftheader.h config/ftheader.h
    PATHS ${_freetype_include_candidates} PATH_SUFFIXES freetype2 freetype NO_DEFAULT_PATH)
endif()

find_path(FREETYPE_INCLUDE_DIR_ft2build ft2build.h
  HINTS
    ENV FREETYPE_DIR
  PATHS
    /usr/X11R6
    /usr/local/X11R6
    /usr/local/X11
    /usr/freeware
    ENV GTKMM_BASEPATH
    [HKEY_CURRENT_USER\\SOFTWARE\\gtkmm\\2.4;Path]
    [HKEY_LOCAL_MACHINE\\SOFTWARE\\gtkmm\\2.4;Path]
  PATH_SUFFIXES include/freetype2 include
)

find_path(FREETYPE_INCLUDE_DIR_freetype2
  NAMES
    freetype/config/ftheader.h
    config/ftheader.h
  HINTS
    ENV FREETYPE_DIR
  PATHS
    /usr/X11R6
    /usr/local/X11R6
    /usr/local/X11
    /usr/freeware
    ENV GTKMM_BASEPATH
    [HKEY_CURRENT_USER\\SOFTWARE\\gtkmm\\2.4;Path]
    [HKEY_LOCAL_MACHINE\\SOFTWARE\\gtkmm\\2.4;Path]
  PATH_SUFFIXES include/freetype2 freetype2 freetype include
)

# set the user variables
if(FREETYPE_INCLUDE_DIR_ft2build AND FREETYPE_INCLUDE_DIR_freetype2)
  set(FREETYPE_INCLUDE_DIRS "${FREETYPE_INCLUDE_DIR_ft2build};${FREETYPE_INCLUDE_DIR_freetype2}")
  list(REMOVE_DUPLICATES FREETYPE_INCLUDE_DIRS)
endif()
set(FREETYPE_LIBRARIES "${FREETYPE_LIBRARY}")

if(EXISTS "${FREETYPE_INCLUDE_DIR_freetype2}/freetype/freetype.h")
  set(FREETYPE_H "${FREETYPE_INCLUDE_DIR_freetype2}/freetype/freetype.h")
elseif(EXISTS "${FREETYPE_INCLUDE_DIR_freetype2}/freetype.h")
  set(FREETYPE_H "${FREETYPE_INCLUDE_DIR_freetype2}/freetype.h")
endif()

if(FREETYPE_INCLUDE_DIR_freetype2 AND FREETYPE_H)
    file(STRINGS "${FREETYPE_H}" freetype_version_str
         REGEX "^#[\t ]*define[\t ]+FREETYPE_(MAJOR|MINOR|PATCH)[\t ]+[0-9]+$")

    unset(FREETYPE_VERSION_STRING)
    foreach(VPART MAJOR MINOR PATCH)
        foreach(VLINE ${freetype_version_str})
            if(VLINE MATCHES "^#[\t ]*define[\t ]+FREETYPE_${VPART}")
                string(REGEX REPLACE "^#[\t ]*define[\t ]+FREETYPE_${VPART}[\t ]+([0-9]+)$" "\\1"
                       FREETYPE_VERSION_PART "${VLINE}")
                if(FREETYPE_VERSION_STRING)
                    set(FREETYPE_VERSION_STRING "${FREETYPE_VERSION_STRING}.${FREETYPE_VERSION_PART}")
                else()
                    set(FREETYPE_VERSION_STRING "${FREETYPE_VERSION_PART}")
                endif()
                unset(FREETYPE_VERSION_PART)
            endif()
        endforeach()
    endforeach()
endif()


# Static archives do not carry the dependencies enabled in FreeType's build.
set(_freetype_dependencies)
set(_freetype_required_dependencies)
set(_freetype_needs_dependencies FALSE)
if (FREETYPE_LIBRARY MATCHES "[.]a$" AND NOT FREETYPE_LIBRARY MATCHES "[.]dll[.]a$")
  set(_freetype_needs_dependencies TRUE)
elseif (FREETYPE_LIBRARY MATCHES "[.][Ll][Ii][Bb]$" AND FREETYPE_INCLUDE_DIRS)
  # MSVC uses .lib for both static archives and DLL import libraries.
  # Only look for private dependencies if the library cannot link alone.
  function(_freetype_check_link)
    include(CheckCXXSourceCompiles)
    set(CMAKE_TRY_COMPILE_TARGET_TYPE EXECUTABLE)
    set(CMAKE_REQUIRED_INCLUDES "${FREETYPE_INCLUDE_DIRS}")
    set(CMAKE_REQUIRED_LIBRARIES "${FREETYPE_LIBRARY}")
    unset(FREETYPE_LINKS_ALONE CACHE)
    check_cxx_source_compiles([=[
      #include <ft2build.h>
      #include FT_FREETYPE_H
      int main() {
        FT_Library library;
        return FT_Init_FreeType(&library) || FT_Done_FreeType(library);
      }
    ]=] FREETYPE_LINKS_ALONE)
  endfunction()

  _freetype_check_link()
  if (NOT FREETYPE_LINKS_ALONE)
    set(_freetype_needs_dependencies TRUE)
  endif()
endif()

if (_freetype_needs_dependencies)
  set(_freetype_options_header "${FREETYPE_INCLUDE_DIR_freetype2}/freetype/config/ftoption.h")
  if (NOT EXISTS "${_freetype_options_header}")
    set(_freetype_options_header "${FREETYPE_INCLUDE_DIR_freetype2}/config/ftoption.h")
  endif()
  if (EXISTS "${_freetype_options_header}")
    file(STRINGS "${_freetype_options_header}" _freetype_options
      REGEX "^[ \t]*#[ \t]*define[ \t]+FT_CONFIG_OPTION_(USE_PNG|USE_BZIP2|USE_BROTLI|SYSTEM_ZLIB|HVF)([ \t]|$)")
    if (_freetype_options MATCHES "FT_CONFIG_OPTION_USE_PNG([ \t;]|$)")
      find_package(PNG QUIET)
      list(APPEND _freetype_required_dependencies PNG_FOUND)
      list(APPEND _freetype_dependencies PNG::PNG)
    endif()
    if (_freetype_options MATCHES "FT_CONFIG_OPTION_USE_BZIP2([ \t;]|$)")
      find_package(BZip2 QUIET)
      list(APPEND _freetype_required_dependencies BZIP2_FOUND)
      list(APPEND _freetype_dependencies BZip2::BZip2)
    endif()
    if (_freetype_options MATCHES "FT_CONFIG_OPTION_USE_BROTLI([ \t;]|$)")
      find_library(FREETYPE_BROTLI_DEC_LIBRARY NAMES brotlidec)
      find_library(FREETYPE_BROTLI_COMMON_LIBRARY NAMES brotlicommon)
      mark_as_advanced(FREETYPE_BROTLI_DEC_LIBRARY FREETYPE_BROTLI_COMMON_LIBRARY)
      list(APPEND _freetype_required_dependencies FREETYPE_BROTLI_DEC_LIBRARY FREETYPE_BROTLI_COMMON_LIBRARY)
      list(APPEND _freetype_dependencies "${FREETYPE_BROTLI_DEC_LIBRARY}" "${FREETYPE_BROTLI_COMMON_LIBRARY}")
    endif()
    if (APPLE AND _freetype_options MATCHES "FT_CONFIG_OPTION_HVF([ \t;]|$)")
      find_library(FREETYPE_HVF_LIBRARY NAMES hvf)
      mark_as_advanced(FREETYPE_HVF_LIBRARY)
      list(APPEND _freetype_required_dependencies FREETYPE_HVF_LIBRARY)
      list(APPEND _freetype_dependencies "${FREETYPE_HVF_LIBRARY}")
    endif()
    if (_freetype_options MATCHES "FT_CONFIG_OPTION_SYSTEM_ZLIB([ \t;]|$)")
      find_package(ZLIB QUIET)
      list(APPEND _freetype_required_dependencies ZLIB_FOUND)
      list(APPEND _freetype_dependencies ZLIB::ZLIB)
    endif()
  endif()
endif()

# handle the QUIETLY and REQUIRED arguments and set FREETYPE_FOUND to TRUE if
# all listed variables are TRUE
include(FindPackageHandleStandardArgs)
FIND_PACKAGE_HANDLE_STANDARD_ARGS(Freetype
                                  REQUIRED_VARS FREETYPE_LIBRARY FREETYPE_INCLUDE_DIRS ${_freetype_required_dependencies}
                                  VERSION_VAR FREETYPE_VERSION_STRING)

mark_as_advanced(FREETYPE_LIBRARY FREETYPE_INCLUDE_DIR_freetype2 FREETYPE_INCLUDE_DIR_ft2build)

# SFML's static package can refer to either target name.
if (Freetype_FOUND)
  if (NOT TARGET freetype)
    add_library(freetype UNKNOWN IMPORTED)
    set_target_properties(freetype PROPERTIES
      IMPORTED_LOCATION "${FREETYPE_LIBRARY}"
      INTERFACE_INCLUDE_DIRECTORIES "${FREETYPE_INCLUDE_DIRS}"
      INTERFACE_LINK_LIBRARIES "${_freetype_dependencies}")
  endif()
  if (NOT TARGET Freetype::Freetype)
    add_library(Freetype::Freetype INTERFACE IMPORTED)
    set_property(TARGET Freetype::Freetype PROPERTY INTERFACE_LINK_LIBRARIES freetype)
  endif()
endif()
