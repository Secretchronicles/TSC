# Try to find the CEGUI library.
# Only works for CEGUI >= 0.8.0.
# The following variables will be defined:
#
# CEGUI_FOUND - Do we have CEGUI?
# CEGUI_INCLUDE_DIR - Headers for CEGUI
# CEGUI_LIBRARIES - Libraries for CEGUI
# CEGUI_DEFINITIONS - C/CXX flags
#
# Usage:
#
#   FindPackage(CEGUI COMPONENTS OpenGL)
#
# The COMPONENTS part defines the CEGUI renderer to use; the example
# above will find the OpenGL renderer.
#
# Copyright © 2014, 2016 Marvin Gülker

########################################
# pkg-config

find_package(PkgConfig QUIET)

# Check if we can find it with pkg-config.
# (No, I don’t know why they decided to rename
# themselves to CEGUI-0, really!)
if (PkgConfig_FOUND)
  pkg_search_module(PKG_CEGUI QUIET CEGUI CEGUI-0)
endif()

########################################
# Include dir

# CEGUI’s pkg-config file is broken -- it says /usr/include/cegui-0/cegui,
# but the real include dir is /usr/include/cegui-0/CEGUI. I hate Windows
# devs who don’t care about casefolding. Also the appended "-0" CEGUI
# uses causes problems for CMake, so we give additional PATH_SUFFIXES
# to try.
find_path( CEGUI_INCLUDE_DIR CEGUI/CEGUI.h
  HINTS ${PKG_CEGUI_INCLUDE_DIRS} /usr/include/cegui-0/CEGUI
  PATH_SUFFIXES cegui-0 CEGUI)

########################################
# The libraries

# We need to find a lot of libraries, so this macro
# does the main work here.
macro(find_cegui_library LIBNAME)
  # CEGUI 0.8 scattered its libraries over /usr/lib and
  # /usr/lib/cegui-0.8, AND it sometimes has a "-0" appended
  # to the library name.
  set(_CEGUI_shared_names CEGUI${LIBNAME} CEGUI${LIBNAME}-0)
  set(_CEGUI_static_names CEGUI${LIBNAME}_Static CEGUI${LIBNAME}-0_Static)
  if ("${LIBNAME}" STREQUAL "Base")
    set(_CEGUI_names ${_CEGUI_shared_names} ${_CEGUI_static_names})
  elseif (_CEGUI_static)
    set(_CEGUI_names ${_CEGUI_static_names})
  else()
    set(_CEGUI_names ${_CEGUI_shared_names})
  endif()
  # Match CEGUI's Debug postfix on Windows and macOS. Once the base
  # selects suffixed libraries, require the same build for each module.
  if (_CEGUI_debug)
    list(TRANSFORM _CEGUI_names APPEND "_d")
    find_library(CEGUI_${LIBNAME}_DEBUG_LIBRARY NAMES ${_CEGUI_names}
      HINTS ${PKG_CEGUI_LIBRARY_DIRS} PATH_SUFFIXES cegui-0.8)
    mark_as_advanced(CEGUI_${LIBNAME}_DEBUG_LIBRARY)
    if (CEGUI_${LIBNAME}_DEBUG_LIBRARY OR NOT "${LIBNAME}" STREQUAL "Base")
      set(CEGUI_${LIBNAME}_LIBRARY "${CEGUI_${LIBNAME}_DEBUG_LIBRARY}")
    else()
      set(_CEGUI_debug FALSE)
      list(TRANSFORM _CEGUI_names REPLACE "_d$" "")
    endif()
  endif()
  if (NOT _CEGUI_debug)
    find_library( CEGUI_${LIBNAME}_LIBRARY
                  NAMES ${_CEGUI_names}
                  HINTS ${PKG_CEGUI_LIBRARY_DIRS}
                  PATH_SUFFIXES cegui-0.8 )
  endif()

  # find_library reuses cached paths, including user-supplied overrides.
  # Reject a module of the wrong linkage even when it came from the cache.
  if (CEGUI_${LIBNAME}_LIBRARY AND NOT "${LIBNAME}" STREQUAL "Base")
    set(_CEGUI_module_static FALSE)
    if (CEGUI_${LIBNAME}_LIBRARY MATCHES "${_CEGUI_static_suffix}")
      set(_CEGUI_module_static TRUE)
    endif()
    if (NOT _CEGUI_module_static STREQUAL _CEGUI_static)
      set(CEGUI_${LIBNAME}_LIBRARY "CEGUI_${LIBNAME}_LIBRARY-NOTFOUND")
    endif()
  endif()
  set(_CEGUI_${LIBNAME}_link "${CEGUI_${LIBNAME}_LIBRARY}")
  if (_CEGUI_multi_debug AND CEGUI_${LIBNAME}_LIBRARY)
    if (CEGUI_${LIBNAME}_LIBRARY MATCHES "${_CEGUI_static_suffix}")
      set(_CEGUI_names ${_CEGUI_static_names})
    else()
      set(_CEGUI_names ${_CEGUI_shared_names})
    endif()
    list(TRANSFORM _CEGUI_names APPEND "_d")
    find_library(CEGUI_${LIBNAME}_DEBUG_LIBRARY NAMES ${_CEGUI_names}
      HINTS ${PKG_CEGUI_LIBRARY_DIRS} PATH_SUFFIXES cegui-0.8)
    mark_as_advanced(CEGUI_${LIBNAME}_DEBUG_LIBRARY)
    if ("${LIBNAME}" STREQUAL "Base" AND NOT CEGUI_Base_DEBUG_LIBRARY)
      # Some installed packages use the same library for every configuration.
      set(_CEGUI_multi_debug FALSE)
    elseif (NOT CEGUI_${LIBNAME}_DEBUG_LIBRARY OR
            (CEGUI_${LIBNAME}_DEBUG_LIBRARY MATCHES "${_CEGUI_static_suffix}" AND
             NOT CEGUI_${LIBNAME}_LIBRARY MATCHES "${_CEGUI_static_suffix}") OR
            (CEGUI_${LIBNAME}_LIBRARY MATCHES "${_CEGUI_static_suffix}" AND
             NOT CEGUI_${LIBNAME}_DEBUG_LIBRARY MATCHES "${_CEGUI_static_suffix}"))
      set(CEGUI_${LIBNAME}_LIBRARY "CEGUI_${LIBNAME}_LIBRARY-NOTFOUND")
    else()
      set(_CEGUI_${LIBNAME}_link
        "$<IF:$<CONFIG:Debug>,${CEGUI_${LIBNAME}_DEBUG_LIBRARY},${CEGUI_${LIBNAME}_LIBRARY}>")
    endif()
  endif()
  mark_as_advanced(CEGUI_${LIBNAME}_LIBRARY)
endmacro()

# The base library determines the linkage used to look for the other modules.
# Windows uses .lib for both static archives and DLL import libraries.
set(_CEGUI_static_suffix "_Static(_d)?[.](a|lib)$")
set(_CEGUI_debug FALSE)
if ((WIN32 OR APPLE) AND CMAKE_BUILD_TYPE MATCHES "^[Dd][Ee][Bb][Uu][Gg]$")
  set(_CEGUI_debug TRUE)
endif()
set(_CEGUI_multi_debug FALSE)
if ((WIN32 OR APPLE) AND CMAKE_CONFIGURATION_TYPES)
  set(_CEGUI_multi_debug TRUE)
endif()
set(_CEGUI_static FALSE)
find_cegui_library(Base)
if (CEGUI_Base_LIBRARY MATCHES "${_CEGUI_static_suffix}")
  set(_CEGUI_static TRUE)
endif()
find_cegui_library(CoreWindowRendererSet)
find_cegui_library(STBImageCodec)

# Honor an explicit parser override, otherwise follow the installed CEGUI
# configuration when it defaults to a parser that TSC supports.
set(_CEGUI_auto_parser FALSE)
if (NOT DEFINED CEGUI_USE_EXPAT)
  set(_CEGUI_auto_parser TRUE)
  set(CEGUI_USE_EXPAT OFF)
  if (EXISTS "${CEGUI_INCLUDE_DIR}/CEGUI/Config.h")
    file(STRINGS "${CEGUI_INCLUDE_DIR}/CEGUI/Config.h" _CEGUI_expat_default
      REGEX "^[ 	]*#[ 	]*define[ 	]+CEGUI_DEFAULT_XMLPARSER[ 	]+ExpatParser([ 	]|$)")
    if (_CEGUI_expat_default)
      set(CEGUI_USE_EXPAT ON)
    endif()
  endif()
endif()
if (CEGUI_USE_EXPAT)
  set(_CEGUI_parser ExpatParser)
else()
  set(_CEGUI_parser LibXMLParser)
endif()
find_cegui_library(${_CEGUI_parser})
# A package may default to a different XML parser or ship only one of the
# modules that TSC supports. Try the other module in automatic mode.
if (_CEGUI_auto_parser AND NOT CEGUI_${_CEGUI_parser}_LIBRARY)
  if (CEGUI_USE_EXPAT)
    set(_CEGUI_other_parser LibXMLParser)
  else()
    set(_CEGUI_other_parser ExpatParser)
  endif()
  find_cegui_library(${_CEGUI_other_parser})
  if (CEGUI_${_CEGUI_other_parser}_LIBRARY)
    set(_CEGUI_parser "${_CEGUI_other_parser}")
    if (_CEGUI_parser STREQUAL "ExpatParser")
      set(CEGUI_USE_EXPAT ON)
    else()
      set(CEGUI_USE_EXPAT OFF)
    endif()
  endif()
endif()

########################################
# The renderers

# Require at least one renderer. Let CMake report unavailable required
# components while allowing an unavailable optional renderer.
set(_CEGUI_has_renderer FALSE)
set(CEGUI_RENDERER_LIBRARIES "")
foreach(COMPONENT IN LISTS CEGUI_FIND_COMPONENTS)
  find_cegui_library("${COMPONENT}Renderer")
  if(CEGUI_${COMPONENT}Renderer_LIBRARY)
    set(_CEGUI_has_renderer TRUE)
    set(CEGUI_${COMPONENT}_FOUND TRUE)
    list(APPEND CEGUI_RENDERER_LIBRARIES "${_CEGUI_${COMPONENT}Renderer_link}")
  else()
    set(CEGUI_${COMPONENT}_FOUND FALSE)
  endif()
endforeach()

# Keep the renderer libraries ahead of the common libraries for static linking.
set(CEGUI_LIBRARIES
  ${CEGUI_RENDERER_LIBRARIES}
  ${_CEGUI_Base_link}
  ${_CEGUI_CoreWindowRendererSet_link}
  ${_CEGUI_STBImageCodec_link}
  ${_CEGUI_${_CEGUI_parser}_link})

########################################
# Flags

# Keep compile flags such as -DCEGUI_STATIC from the package metadata.
# The include directory is published separately. Without -DCEGUI_STATIC,
# Windows headers would declare DLL imports for the static CEGUI library.
set(CEGUI_DEFINITIONS ${PKG_CEGUI_CFLAGS_OTHER})

set(_CEGUI_static_requirements)
if (_CEGUI_static)
  list(APPEND CEGUI_DEFINITIONS -DCEGUI_STATIC)
  # Put the base archive after the modules that reference it.
  list(REMOVE_ITEM CEGUI_LIBRARIES "${_CEGUI_Base_link}")
  list(APPEND CEGUI_LIBRARIES "${_CEGUI_Base_link}")

  # The archives do not carry the link interface of CEGUI's build targets.
  # Use its installed config header to find the enabled optional libraries.
  unset(_CEGUI_features)
  set(_CEGUI_config_header "${CEGUI_INCLUDE_DIR}/CEGUI/Config.h")
  if (EXISTS "${_CEGUI_config_header}")
    file(STRINGS "${_CEGUI_config_header}" _CEGUI_features
      REGEX "^[ \t]*#[ \t]*define[ \t]+CEGUI_(HAS_FREETYPE|HAS_PCRE_REGEX|USE_FRIBIDI|HAS_MINIZIP_RESOURCE_PROVIDER|USE_GLEW|USE_EPOXY)([ \t]|$)")
    list(TRANSFORM _CEGUI_features REPLACE
      "^[ \t]*#[ \t]*define[ \t]+CEGUI_([A-Z_]+).*" "\\1")
  else()
    set(_CEGUI_config_header "")
  endif()
  list(APPEND _CEGUI_static_requirements _CEGUI_config_header)
  macro(_cegui_static_dependency feature)
    if ("${feature}" IN_LIST _CEGUI_features)
      find_library(CEGUI_${feature}_LIBRARY NAMES ${ARGN} HINTS ${PKG_CEGUI_STATIC_LIBRARY_DIRS})
      mark_as_advanced(CEGUI_${feature}_LIBRARY)
      list(APPEND _CEGUI_static_requirements CEGUI_${feature}_LIBRARY)
      list(APPEND CEGUI_LIBRARIES ${CEGUI_${feature}_LIBRARY})
    endif()
  endmacro()
  if ("HAS_FREETYPE" IN_LIST _CEGUI_features)
    find_package(Freetype QUIET)
    list(APPEND _CEGUI_static_requirements Freetype_FOUND)
    if (Freetype_FOUND)
      list(APPEND CEGUI_LIBRARIES Freetype::Freetype)
    endif()
  endif()
  _cegui_static_dependency(HAS_PCRE_REGEX pcre)
  _cegui_static_dependency(USE_FRIBIDI fribidi)
  if ("HAS_MINIZIP_RESOURCE_PROVIDER" IN_LIST _CEGUI_features)
    find_package(Minizip QUIET)
    list(APPEND _CEGUI_static_requirements Minizip_FOUND)
    if (Minizip_FOUND)
      list(APPEND CEGUI_LIBRARIES Minizip::Minizip)
      if (MINGW)
        # CEGUI's Minizip resource provider uses PathMatchSpec on MinGW.
        list(APPEND CEGUI_LIBRARIES shlwapi)
      endif()
    endif()
  endif()

  if (CEGUI_OpenGL_FOUND AND "USE_GLEW" IN_LIST _CEGUI_features)
    find_library(CEGUI_USE_GLEW_LIBRARY NAMES GLEW glew32 glew32s glew
      HINTS ${PKG_CEGUI_STATIC_LIBRARY_DIRS})
    find_path(CEGUI_USE_GLEW_INCLUDE_DIR GL/glew.h
      HINTS ${PKG_CEGUI_INCLUDE_DIRS})
    mark_as_advanced(CEGUI_USE_GLEW_LIBRARY CEGUI_USE_GLEW_INCLUDE_DIR)
    list(APPEND _CEGUI_static_requirements CEGUI_USE_GLEW_LIBRARY CEGUI_USE_GLEW_INCLUDE_DIR)
    if (CEGUI_USE_GLEW_LIBRARY AND CEGUI_USE_GLEW_INCLUDE_DIR)
      if (NOT TARGET CEGUI::GLEW)
        add_library(CEGUI::GLEW UNKNOWN IMPORTED)
        set_target_properties(CEGUI::GLEW PROPERTIES
          IMPORTED_LOCATION "${CEGUI_USE_GLEW_LIBRARY}"
          INTERFACE_INCLUDE_DIRECTORIES "${CEGUI_USE_GLEW_INCLUDE_DIR}")
        if (WIN32)
          get_filename_component(_CEGUI_glew_name "${CEGUI_USE_GLEW_LIBRARY}" NAME)
          string(TOLOWER "${_CEGUI_glew_name}" _CEGUI_glew_name)
          # Windows headers declare dllimport unless the selected GLEW is static.
          if (_CEGUI_glew_name MATCHES "^(lib)?glew32s[.]lib$" OR
              (_CEGUI_glew_name MATCHES "[.]a$" AND NOT _CEGUI_glew_name MATCHES "[.]dll[.]a$"))
            set_property(TARGET CEGUI::GLEW APPEND PROPERTY INTERFACE_COMPILE_DEFINITIONS GLEW_STATIC)
          endif()
        endif()
      endif()
      list(APPEND CEGUI_LIBRARIES CEGUI::GLEW)
    endif()
  endif()

  if (CEGUI_OpenGL_FOUND AND "USE_EPOXY" IN_LIST _CEGUI_features)
    find_package(Epoxy QUIET)
    list(APPEND _CEGUI_static_requirements Epoxy_FOUND)
    if (Epoxy_FOUND)
      list(APPEND CEGUI_LIBRARIES Epoxy::Epoxy)
    endif()
  endif()

  if (CEGUI_USE_EXPAT)
    find_package(EXPAT QUIET)
    list(APPEND _CEGUI_static_requirements EXPAT_FOUND)
    list(APPEND CEGUI_LIBRARIES ${EXPAT_LIBRARIES})
  else()
    find_package(LibXml2 QUIET)
    list(APPEND _CEGUI_static_requirements LIBXML2_FOUND)
    list(APPEND CEGUI_LIBRARIES ${LIBXML2_LIBRARIES})
  endif()
  if (WIN32)
    list(APPEND CEGUI_LIBRARIES winmm)
    if (MSVC)
      # Match CEGUI's Debug-only Windows backtrace support.
      list(APPEND CEGUI_LIBRARIES debug DbgHelp)
    endif()
  else()
    find_package(Iconv QUIET)
    list(APPEND _CEGUI_static_requirements Iconv_FOUND)
    list(APPEND CEGUI_LIBRARIES ${Iconv_LIBRARIES} ${CMAKE_DL_LIBS})
  endif()
endif()


########################################
# Package boilerplate

# Validate each mandatory library independently. A list can be nonempty
# even when an entry is missing.
include(FindPackageHandleStandardArgs)
find_package_handle_standard_args(CEGUI
  REQUIRED_VARS
    CEGUI_INCLUDE_DIR
    CEGUI_Base_LIBRARY
    CEGUI_CoreWindowRendererSet_LIBRARY
    CEGUI_STBImageCodec_LIBRARY
    CEGUI_${_CEGUI_parser}_LIBRARY
    _CEGUI_has_renderer
    ${_CEGUI_static_requirements}
  HANDLE_COMPONENTS
  REASON_FAILURE_MESSAGE "Select an available renderer with COMPONENTS, for example OpenGL.")

# These variables may be set by the configuring user if
# he knows what he is doing.
mark_as_advanced(CEGUI_INCLUDE_DIR)
