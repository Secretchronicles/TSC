#############################################################################
# FindLibXmlPP.cmake - CMake module for finding libxml++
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

include(FindPackageHandleStandardArgs)
include(CheckCXXSourceCompiles)

function(_xmlpp_check_link result)
  set(CMAKE_TRY_COMPILE_TARGET_TYPE EXECUTABLE)
  set(CMAKE_REQUIRED_INCLUDES ${LibXmlPP_INCLUDE_DIRS})
  set(CMAKE_REQUIRED_LIBRARIES ${LibXmlPP_LIBRARIES})
  # Match the game's C++17 compatibility setting for the SAX header.
  if (MSVC AND LibXmlPP_FIND_VERSION VERSION_LESS 3)
    list(APPEND CMAKE_REQUIRED_DEFINITIONS -D_HAS_AUTO_PTR_ETC=1)
  endif()
  unset(${result} CACHE)
  check_cxx_source_compiles([=[
    #include <libxml++/parsers/saxparser.h>
    int main() {
      xmlpp::SaxParser parser;
      parser.parse_memory("<level/>");
      return 0;
    }
  ]=] ${result})
endfunction()

# Match headers and libraries to the requested ABI when several coexist.
set(_xmlpp_abi "libxml++-${LibXmlPP_FIND_VERSION}")
# Cache ABI-specific results separately when reconfiguring an existing build.
string(REPLACE "." "_" _xmlpp_abi_key "${LibXmlPP_FIND_VERSION}")
set(_xmlpp_pkg "PKG_LibXmlPP_${_xmlpp_abi_key}")
find_package(PkgConfig QUIET)
if (PkgConfig_FOUND)
  pkg_check_modules(${_xmlpp_pkg} QUIET IMPORTED_TARGET "${_xmlpp_abi}")
endif()

# pkgconf can report a module version even when a missing dependency
# leaves its compile and link metadata empty.
if (PkgConfig_FOUND AND TARGET PkgConfig::${_xmlpp_pkg} AND
    ${_xmlpp_pkg}_INCLUDE_DIRS AND ${_xmlpp_pkg}_LIBRARIES)
  set(LibXmlPP_LIBRARIES PkgConfig::${_xmlpp_pkg})
  set(LibXmlPP_INCLUDE_DIRS ${${_xmlpp_pkg}_INCLUDE_DIRS})
  _xmlpp_check_link(LibXmlPP_PKG_LINKS)
  if (LibXmlPP_PKG_LINKS)
    find_package_handle_standard_args(LibXmlPP REQUIRED_VARS LibXmlPP_LIBRARIES
      VERSION_VAR ${_xmlpp_pkg}_VERSION)
    return()
  endif()
endif()

find_package(LibXml2 QUIET)
find_library(LibXmlPP_${_xmlpp_abi_key}_LIBRARY NAMES "xml++-${LibXmlPP_FIND_VERSION}" "libxml++-${LibXmlPP_FIND_VERSION}"
  HINTS ${${_xmlpp_pkg}_LIBRARY_DIRS})
set(LibXmlPP_LIBRARY "${LibXmlPP_${_xmlpp_abi_key}_LIBRARY}")
find_library(LibXmlPP_GlibMM_LIBRARY NAMES glibmm-2.4 libglibmm-2.4)
find_library(LibXmlPP_Glib_LIBRARY NAMES glib-2.0 libglib-2.0)
find_library(LibXmlPP_GObject_LIBRARY NAMES gobject-2.0 libgobject-2.0)
find_library(LibXmlPP_SigC_LIBRARY NAMES sigc-2.0 libsigc-2.0)

# Find public headers beside the selected library before considering other
# installations. The extra parent covers multiarch lib directories.
function(_xmlpp_find_public_headers result library header suffix)
  if (library)
    get_filename_component(_libdir "${library}" DIRECTORY)
    find_path(${result} "${header}"
      PATHS "${_libdir}/../include" "${_libdir}/../../include"
      PATH_SUFFIXES "${suffix}" NO_DEFAULT_PATH)
  endif()
  if (NOT ${result})
    find_path(${result} "${header}" PATH_SUFFIXES "${suffix}")
  endif()
endfunction()

_xmlpp_find_public_headers(LibXmlPP_${_xmlpp_abi_key}_INCLUDE_DIR "${LibXmlPP_LIBRARY}" libxml++/document.h "${_xmlpp_abi}")
set(LibXmlPP_INCLUDE_DIR "${LibXmlPP_${_xmlpp_abi_key}_INCLUDE_DIR}")
_xmlpp_find_public_headers(LibXmlPP_GlibMM_INCLUDE_DIR "${LibXmlPP_GlibMM_LIBRARY}" glibmm/ustring.h glibmm-2.4)
_xmlpp_find_public_headers(LibXmlPP_Glib_INCLUDE_DIR "${LibXmlPP_Glib_LIBRARY}" glib.h glib-2.0)
_xmlpp_find_public_headers(LibXmlPP_SigC_INCLUDE_DIR "${LibXmlPP_SigC_LIBRARY}" sigc++/sigc++.h sigc++-2.0)

# Generated headers live alongside the corresponding libraries. Using
# that directory also handles multiarch lib directories.
function(_xmlpp_find_config result library header suffix)
  get_filename_component(_libdir "${library}" DIRECTORY)
  # Prefer the generated header from the selected library's installation.
  find_path(${result} "${header}" PATHS "${_libdir}/${suffix}/include" NO_DEFAULT_PATH)
  if (NOT ${result})
    # Some packages install the generated header in a separate include prefix.
    find_path(${result} "${header}")
  endif()
endfunction()

_xmlpp_find_config(LibXmlPP_${_xmlpp_abi_key}_Config_INCLUDE_DIR "${LibXmlPP_LIBRARY}" libxml++config.h "${_xmlpp_abi}")
set(LibXmlPP_Config_INCLUDE_DIR "${LibXmlPP_${_xmlpp_abi_key}_Config_INCLUDE_DIR}")
_xmlpp_find_config(LibXmlPP_GlibMM_Config_INCLUDE_DIR "${LibXmlPP_GlibMM_LIBRARY}" glibmmconfig.h glibmm-2.4)
_xmlpp_find_config(LibXmlPP_Glib_Config_INCLUDE_DIR "${LibXmlPP_Glib_LIBRARY}" glibconfig.h glib-2.0)
_xmlpp_find_config(LibXmlPP_SigC_Config_INCLUDE_DIR "${LibXmlPP_SigC_LIBRARY}" sigc++config.h sigc++-2.0)

set(LibXmlPP_LIBRARIES
    ${LibXmlPP_LIBRARY} LibXml2::LibXml2 ${LibXmlPP_GlibMM_LIBRARY}
    ${LibXmlPP_GObject_LIBRARY} ${LibXmlPP_SigC_LIBRARY} ${LibXmlPP_Glib_LIBRARY})
set(LibXmlPP_INCLUDE_DIRS
    ${LibXmlPP_INCLUDE_DIR} ${LibXmlPP_Config_INCLUDE_DIR}
    ${LibXmlPP_GlibMM_INCLUDE_DIR} ${LibXmlPP_GlibMM_Config_INCLUDE_DIR}
    ${LibXmlPP_Glib_INCLUDE_DIR} ${LibXmlPP_Glib_Config_INCLUDE_DIR}
    ${LibXmlPP_SigC_INCLUDE_DIR} ${LibXmlPP_SigC_Config_INCLUDE_DIR})

set(_xmlpp_fallback_requirements
  LibXml2_FOUND LibXmlPP_LIBRARY LibXmlPP_GlibMM_LIBRARY LibXmlPP_GObject_LIBRARY
  LibXmlPP_SigC_LIBRARY LibXmlPP_Glib_LIBRARY LibXmlPP_INCLUDE_DIR LibXmlPP_Config_INCLUDE_DIR
  LibXmlPP_GlibMM_INCLUDE_DIR LibXmlPP_GlibMM_Config_INCLUDE_DIR LibXmlPP_Glib_INCLUDE_DIR
  LibXmlPP_Glib_Config_INCLUDE_DIR LibXmlPP_SigC_INCLUDE_DIR LibXmlPP_SigC_Config_INCLUDE_DIR)

set(_xmlpp_fallback_ready TRUE)
foreach(requirement IN LISTS _xmlpp_fallback_requirements)
  if (NOT ${requirement})
    set(_xmlpp_fallback_ready FALSE)
    break()
  endif()
endforeach()
if (_xmlpp_fallback_ready)
  _xmlpp_check_link(LibXmlPP_LINKS)
else()
  set(LibXmlPP_LINKS FALSE)
endif()
find_package_handle_standard_args(LibXmlPP
  REQUIRED_VARS ${_xmlpp_fallback_requirements} LibXmlPP_LINKS
  REASON_FAILURE_MESSAGE "Use libxml++ headers and libraries that link for the target architecture.")
