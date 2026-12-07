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

# Match headers and libraries to the requested ABI when several coexist.
set(_xmlpp_abi "libxml++-${LibXmlPP_FIND_VERSION}")
find_package(PkgConfig QUIET)
if (PkgConfig_FOUND)
  pkg_check_modules(PKG_LibXmlPP QUIET IMPORTED_TARGET "${_xmlpp_abi}")
endif()

if (PkgConfig_FOUND AND TARGET PkgConfig::PKG_LibXmlPP)
  set(LibXmlPP_LIBRARIES PkgConfig::PKG_LibXmlPP)
  set(LibXmlPP_INCLUDE_DIRS ${PKG_LibXmlPP_INCLUDE_DIRS})
  find_package_handle_standard_args(LibXmlPP REQUIRED_VARS LibXmlPP_LIBRARIES
    VERSION_VAR PKG_LibXmlPP_VERSION)
  return()
endif()

find_package(LibXml2 QUIET)
find_library(LibXmlPP_LIBRARY NAMES "xml++-${LibXmlPP_FIND_VERSION}")
find_library(LibXmlPP_GlibMM_LIBRARY NAMES glibmm-2.4)
find_library(LibXmlPP_Glib_LIBRARY NAMES glib-2.0)
find_library(LibXmlPP_GObject_LIBRARY NAMES gobject-2.0)
find_library(LibXmlPP_SigC_LIBRARY NAMES sigc-2.0)

find_path(LibXmlPP_INCLUDE_DIR libxml++/document.h PATH_SUFFIXES "${_xmlpp_abi}")
find_path(LibXmlPP_GlibMM_INCLUDE_DIR glibmm/ustring.h PATH_SUFFIXES glibmm-2.4)
find_path(LibXmlPP_Glib_INCLUDE_DIR glib.h PATH_SUFFIXES glib-2.0)
find_path(LibXmlPP_SigC_INCLUDE_DIR sigc++/sigc++.h PATH_SUFFIXES sigc++-2.0)

# Generated headers live alongside the corresponding libraries. Using
# that directory also handles multiarch lib directories.
function(_xmlpp_find_config result library header suffix)
  get_filename_component(_libdir "${library}" DIRECTORY)
  find_path(${result} "${header}" HINTS "${_libdir}/${suffix}/include")
endfunction()

_xmlpp_find_config(LibXmlPP_Config_INCLUDE_DIR "${LibXmlPP_LIBRARY}" libxml++config.h "${_xmlpp_abi}")
_xmlpp_find_config(LibXmlPP_GlibMM_Config_INCLUDE_DIR "${LibXmlPP_GlibMM_LIBRARY}" glibmmconfig.h glibmm-2.4)
_xmlpp_find_config(LibXmlPP_Glib_Config_INCLUDE_DIR "${LibXmlPP_Glib_LIBRARY}" glibconfig.h glib-2.0)
_xmlpp_find_config(LibXmlPP_SigC_Config_INCLUDE_DIR "${LibXmlPP_SigC_LIBRARY}" sigc++config.h sigc++-2.0)

find_package_handle_standard_args(LibXmlPP REQUIRED_VARS
  LibXml2_FOUND LibXmlPP_LIBRARY LibXmlPP_GlibMM_LIBRARY LibXmlPP_GObject_LIBRARY
  LibXmlPP_SigC_LIBRARY LibXmlPP_Glib_LIBRARY LibXmlPP_INCLUDE_DIR LibXmlPP_Config_INCLUDE_DIR
  LibXmlPP_GlibMM_INCLUDE_DIR LibXmlPP_GlibMM_Config_INCLUDE_DIR LibXmlPP_Glib_INCLUDE_DIR
  LibXmlPP_Glib_Config_INCLUDE_DIR LibXmlPP_SigC_INCLUDE_DIR LibXmlPP_SigC_Config_INCLUDE_DIR)

if (LibXmlPP_FOUND)
  set(LibXmlPP_LIBRARIES
    ${LibXmlPP_LIBRARY} LibXml2::LibXml2 ${LibXmlPP_GlibMM_LIBRARY}
    ${LibXmlPP_GObject_LIBRARY} ${LibXmlPP_SigC_LIBRARY} ${LibXmlPP_Glib_LIBRARY})
  set(LibXmlPP_INCLUDE_DIRS
    ${LibXmlPP_INCLUDE_DIR} ${LibXmlPP_Config_INCLUDE_DIR}
    ${LibXmlPP_GlibMM_INCLUDE_DIR} ${LibXmlPP_GlibMM_Config_INCLUDE_DIR}
    ${LibXmlPP_Glib_INCLUDE_DIR} ${LibXmlPP_Glib_Config_INCLUDE_DIR}
    ${LibXmlPP_SigC_INCLUDE_DIR} ${LibXmlPP_SigC_Config_INCLUDE_DIR})
endif()
