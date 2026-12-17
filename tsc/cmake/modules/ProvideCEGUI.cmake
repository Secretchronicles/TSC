#############################################################################
# ProvideCEGUI.cmake - Compiles CEGUI from source
#
# Copyright © 2012-2024 The TSC Contributors
#############################################################################

# This is required for TSC's config.hpp
set(CEGUI_USE_EXPAT 1)

# CEGUI dependencies. No DevIL: TSC uses CEGUI's built-in STB image codec (see
# the note by the CMAKE_ARGS below), which needs no external image library.
find_package(Freetype REQUIRED)
find_package(EXPAT REQUIRED)
find_package(GLEW REQUIRED)

# Which name GLEW answers to depends on HOW it was found, and that differs by
# platform. GLEW 2.3 ships a CMake CONFIG package; 2.2 does not.
#
#   Ubuntu 26.04, GLEW 2.2.0   no config package, so CMake's own FindGLEW
#                              module runs and sets GLEW_LIBRARIES.
#   Debian 14 and macOS, 2.3.1 the config package wins -
#                              "Found GLEW: .../cmake/glew/glew-config.cmake" -
#                              and it exports the imported targets GLEW::glew
#                              and GLEW::glew_s WITHOUT setting the module
#                              variables. ${GLEW_LIBRARIES} then carried
#                              GLEW_LIBRARY-NOTFOUND, and the generate step
#                              stopped with "variables ... set to NOTFOUND:
#                              GLEW_LIBRARY" after configuring had said Found.
#
# So ask for a target first and fall back to the variable, rather than assuming
# one of the two ways GLEW can arrive.
if (TARGET GLEW::GLEW)
  set(TSC_GLEW_LIBRARIES GLEW::GLEW)      # CMake's FindGLEW module
elseif (TARGET GLEW::glew)
  set(TSC_GLEW_LIBRARIES GLEW::glew)      # GLEW's own config package, shared
elseif (TARGET GLEW::glew_s)
  set(TSC_GLEW_LIBRARIES GLEW::glew_s)    # ditto, static-only install
else()
  set(TSC_GLEW_LIBRARIES ${GLEW_LIBRARIES})
endif()
message(STATUS "GLEW links as: ${TSC_GLEW_LIBRARIES}")

find_package(GLM REQUIRED)

# Use the platform's static archive name and CEGUI's Debug suffix when its
# sub-build follows the parent configuration.
get_property(_cegui_multi_config GLOBAL PROPERTY GENERATOR_IS_MULTI_CONFIG)
set(_cegui_build_type Release)
if (MSVC AND CMAKE_BUILD_TYPE)
  set(_cegui_build_type "${CMAKE_BUILD_TYPE}")
endif()
set(_cegui_debug_suffix "")
if ((WIN32 OR APPLE) AND (_cegui_multi_config OR _cegui_build_type STREQUAL "Debug"))
  set(_cegui_debug_suffix "$<$<CONFIG:Debug>:_d>")
endif()

set(CEGUI_LIBRARIES)
foreach(_cegui_library CEGUIOpenGLRenderer-0 CEGUIBase-0
    CEGUICoreWindowRendererSet CEGUIExpatParser CEGUISTBImageCodec)
  list(APPEND CEGUI_LIBRARIES
    "${TSC_BINARY_DIR}/cegui-install/lib/${CMAKE_STATIC_LIBRARY_PREFIX}${_cegui_library}_Static${_cegui_debug_suffix}${CMAKE_STATIC_LIBRARY_SUFFIX}")
endforeach()

# An ExternalProject is a SEPARATE cmake run: it inherits nothing from this one
# except what CMAKE_ARGS names. On macOS that is the difference between a build
# and a link error, because the architecture is a cache variable.
#
# Every macOS job failed here. Mac.yml configures TSC with
# -DCMAKE_OSX_ARCHITECTURES=arm64 (or x86_64), CEGUI's own cmake run never saw
# it, defaulted to x86_64, and linked against the arm64 Homebrew libraries
# beside it:
#
#   /usr/bin/c++ ... -arch x86_64 -mmacosx-version-min=13.0 -dynamiclib ...
#   Undefined symbols for architecture x86_64:
#   ld: symbol(s) not found for architecture x86_64
#
# It says "x86_64" even in the two arm64 jobs, which is what gives it away: the
# arch in that link line is not the one the job asked for. So the release got no
# .dmg at all - and no universal one either, since that job needs both halves.
#
# On Apple, use the parent CMake architecture by default because CEGUI's
# own fallback is x86_64. An explicit architecture, sysroot or deployment
# target must also reach the sub-build so its libraries match the game.
set(TSC_CEGUI_PLATFORM_ARGS "-DGLM_H_PATH=${GLM_HEADER}")
if (DEFINED CMAKE_DISABLE_FIND_PACKAGE_PkgConfig)
  list(APPEND TSC_CEGUI_PLATFORM_ARGS
    "-DCMAKE_DISABLE_FIND_PACKAGE_PkgConfig:BOOL=${CMAKE_DISABLE_FIND_PACKAGE_PkgConfig}")
endif()
# CEGUI must resolve dependencies with the same toolchain as the game.
if (CMAKE_TOOLCHAIN_FILE)
  get_filename_component(_cegui_toolchain "${CMAKE_TOOLCHAIN_FILE}" ABSOLUTE
    BASE_DIR "${CMAKE_BINARY_DIR}")
  if (NOT EXISTS "${_cegui_toolchain}")
    get_filename_component(_cegui_toolchain "${CMAKE_TOOLCHAIN_FILE}" ABSOLUTE
      BASE_DIR "${CMAKE_SOURCE_DIR}")
  endif()
  list(APPEND TSC_CEGUI_PLATFORM_ARGS "-DCMAKE_TOOLCHAIN_FILE:FILEPATH=${_cegui_toolchain}")
  foreach(_setting VCPKG_TARGET_TRIPLET VCPKG_HOST_TRIPLET
                   VCPKG_INSTALLED_DIR VCPKG_CHAINLOAD_TOOLCHAIN_FILE)
    if (DEFINED ${_setting})
      list(APPEND TSC_CEGUI_PLATFORM_ARGS "-D${_setting}=${${_setting}}")
    endif()
  endforeach()
endif()
if (APPLE)
  if (NOT CMAKE_OSX_ARCHITECTURES AND CMAKE_SYSTEM_PROCESSOR)
    list(APPEND TSC_CEGUI_PLATFORM_ARGS "-DCMAKE_OSX_ARCHITECTURES=${CMAKE_SYSTEM_PROCESSOR}")
  endif()
  # Use the caller's dependency exclusions so CEGUI cannot pick a library
  # for the other CPU from a system-default prefix.
  foreach (osx_var CMAKE_OSX_ARCHITECTURES CMAKE_OSX_DEPLOYMENT_TARGET CMAKE_OSX_SYSROOT
                   CMAKE_IGNORE_PREFIX_PATH)
    if (${osx_var})
      # A multi-arch architecture value is a cmake LIST - "arm64;x86_64" - and a
      # list expanded into CMAKE_ARGS splits at the semicolon into two separate
      # arguments, so CEGUI would be configured with "-DCMAKE_OSX_ARCHITECTURES=arm64"
      # and a stray "x86_64". Encode it as | and let ExternalProject's
      # LIST_SEPARATOR below put the semicolon back.
      #
      # Mac.yml passes ONE arch per job today and welds the two builds with lipo
      # afterwards - a single-job universal build would need every Homebrew
      # dependency to be universal too - so this does not arise yet. It is here
      # because a silently split argument is not a thing to find out about later.
      string(REPLACE ";" "|" osx_value "${${osx_var}}")
      list(APPEND TSC_CEGUI_PLATFORM_ARGS "-D${osx_var}=${osx_value}")
    endif()
  endforeach()
  message(STATUS "CEGUI sub-build inherits: ${TSC_CEGUI_PLATFORM_ARGS}")
endif()

# CEGUI's SEPARATE cmake run uses its OWN bundled dependency finders, with their
# own cache variables (GLEW_LIB/GLEW_H_PATH, IL_LIB/IL_H_PATH), NOT the results of
# the outer find_package(GLEW)/find_package(DevIL) above. Both of those finders
# miss libraries the outer build found, and each miss is fatal in its own way:
#
#   * GLEW - the finder searches for a library named GLEW/glew. It misses it on
#     more than Windows (MSYS2 names it glew32; and it also missed on the Flatpak
#     runtime, where the outer build found it fine), and then reports
#       Could NOT find GLEW (missing: GLEW_LIB GLEW_H_PATH)
#     and stops the whole configure with
#       Building the old OpenGL renderer module is only supported using GLEW.
#
#   * DevIL - its finder misses IL_LIB, so the DevIL image codec COMPILES (its
#     headers are found, on macOS via the forwarded CMAKE_PREFIX_PATH below) but
#     links no libIL, and every macOS and Windows job died linking it with
#       Undefined symbols ... _ilInit    /    undefined reference to __imp_ilInit
#     Forwarding CMAKE_PREFIX_PATH alone did NOT fix this: the header was found,
#     the LIBRARY was still not on the link line, because IL_LIB was never set.
#
# So resolve BOTH by hand from what the OUTER build already found and hand them to
# CEGUI's cache variables. This runs on EVERY platform, because the same two
# finders miss on Flatpak (GLEW), on macOS and Windows (DevIL), and on armhf - a
# hint that names the library the outer build is already using cannot make a
# working finder worse, and it is the only thing that makes the failing ones pass.

# Use the same GLEW installation to compile CEGUI and link TSC.
if (TARGET "${TSC_GLEW_LIBRARIES}")
  get_target_property(_glew_includes "${TSC_GLEW_LIBRARIES}" INTERFACE_INCLUDE_DIRECTORIES)
  foreach (_include IN LISTS _glew_includes)
    if (EXISTS "${_include}/GL/glew.h")
      set(TSC_CEGUI_GLEW_INC "${_include}")
      break()
    endif()
  endforeach()
  # On Windows CEGUI needs the import library rather than the runtime DLL.
  set(TSC_CEGUI_GLEW_LIB "$<TARGET_LINKER_FILE:${TSC_GLEW_LIBRARIES}>")
else()
  find_library(TSC_CEGUI_GLEW_LIB NAMES glew32 GLEW glew
    HINTS "${GLEW_INCLUDE_DIRS}/../lib")
endif()
if (NOT TSC_CEGUI_GLEW_INC)
  find_path(TSC_CEGUI_GLEW_INC NAMES GL/glew.h HINTS ${GLEW_INCLUDE_DIRS})
endif()

if (TSC_CEGUI_GLEW_INC AND TSC_CEGUI_GLEW_LIB)
  list(APPEND TSC_CEGUI_PLATFORM_ARGS
    "-DGLEW_H_PATH=${TSC_CEGUI_GLEW_INC}"
    "-DGLEW_LIB=${TSC_CEGUI_GLEW_LIB}"
    "-DGLEW_LIB_DBG=${TSC_CEGUI_GLEW_LIB}"
    "-DGLEW_LIB_STATIC=${TSC_CEGUI_GLEW_LIB}"
    "-DGLEW_LIB_STATIC_DBG=${TSC_CEGUI_GLEW_LIB}")
else()
  message(WARNING "GLEW not resolved for the CEGUI sub-build; its finder may still fail")
endif()

# No DevIL. CEGUI's DevIL image codec needs an external libIL, and when CEGUI is
# built in its STATIC configuration (below) its DevIL finder demands a STATIC
# libIL archive - IL_LIB_STATIC. macOS (Homebrew) and Windows (MSYS2) ship only
# a SHARED libIL, so that finder reported
#   Could NOT find IL (missing: IL_LIB_STATIC IL_LIB_STATIC_DBG)
# and the codec never built - through several rounds of trying to feed it the
# shared library as the static one, which its finder rejects. TSC only needs to
# decode PNG imagesets, so it uses CEGUI's built-in STB image codec instead
# (stb_image, a vendored header - no external library to find, static or shared,
# on any platform). See the -DCEGUI_BUILD_IMAGECODEC_STB=ON / _DEVIL=OFF switch in
# CMAKE_ARGS below and CEGUI::STBImageCodec in tsc/src/video/video.cpp.

# The CEGUI sub-build is a separate cmake run, so it also does not inherit
# CMAKE_PREFIX_PATH - the prefix the outer build was told to search (Homebrew on
# macOS, from Mac.yml's -DCMAKE_PREFIX_PATH="$(brew --prefix)"). Forward it so
# CEGUI's finders locate the same freetype, GLEW and expat the outer build used;
# without it those sit outside CEGUI's default search and the sub-build fails to
# configure. A cmake LIST is semicolon-separated; encode it as | and let
# ExternalProject's LIST_SEPARATOR put the semicolons back (see the arch note
# above).
if (CMAKE_PREFIX_PATH)
  string(REPLACE ";" "|" _tsc_cegui_prefix "${CMAKE_PREFIX_PATH}")
  list(APPEND TSC_CEGUI_PLATFORM_ARGS "-DCMAKE_PREFIX_PATH=${_tsc_cegui_prefix}")
  message(STATUS "CEGUI sub-build CMAKE_PREFIX_PATH: ${_tsc_cegui_prefix}")
endif()

ExternalProject_Add(
  cegui
  DOWNLOAD_COMMAND ${CMAKE_COMMAND} -E make_directory <SOURCE_DIR>
  SOURCE_DIR "${TSC_BINARY_DIR}/cegui-source"
  BINARY_DIR "${TSC_BINARY_DIR}/cegui-build"
  INSTALL_DIR "${TSC_BINARY_DIR}/cegui-install"
  # cegui-stb-greyscale.patch: the STB codec decodes a greyscale PNG to ONE
  # channel and greyscale+alpha to TWO, then rejects both because CEGUI's
  # Texture has no pixel format for them - "Invalid image format. Only RGB and
  # RGBA images are supported". 38 of the game's 1029 PNGs are greyscale, and
  # each one the GUI touched printed a CEGUI::RendererException and drew a dummy
  # image instead. The patch asks stb to widen those two cases to RGBA, which is
  # the same decoder doing the conversion the caller would otherwise have to do,
  # and leaves 3- and 4-channel images untouched. Converting the assets would
  # have fixed these 38 files only; this fixes any greyscale PNG, including one
  # in somebody's own level.
  # cegui-std-regex.patch: CEGUI's editbox validation is PCRE-only, and
  # System::createRegexMatcher() returns 0 when CEGUI is built without PCRE. An
  # Editbox with no validator THROWS from setValidationString - which every
  # Spinner calls - so a PCRE-less build could not show a spinner at all: the
  # 2.2.0-beta2 AppImage aborted the moment the Options menu was opened, on
  # game_spinner_camera_hor_speed. The patch adds a std::regex matcher and
  # returns it on that path, so validation works with no external library.
  # A changed patch command can rerun without another download. Reset the staged
  # source instead of trying to apply the patches to an already patched tree.
  PATCH_COMMAND ${CMAKE_COMMAND} "-Dsource=${TSC_SOURCE_DIR}/../cegui"
    "-Ddestination=<SOURCE_DIR>" -P "${TSC_SOURCE_DIR}/cmake/ResetExternalSource.cmake"

    COMMAND "${TSC_PATCH_EXECUTABLE}" -f -p1 -i "${TSC_SOURCE_DIR}/../cegui-cpp11.patch"
    COMMAND "${TSC_PATCH_EXECUTABLE}" -f -p1 -i "${TSC_SOURCE_DIR}/../cegui-cmake-policy.patch"
    COMMAND "${TSC_PATCH_EXECUTABLE}" -f -p1 -i "${TSC_SOURCE_DIR}/../cegui-stb-greyscale.patch"
    COMMAND "${TSC_PATCH_EXECUTABLE}" -f -p1 -i "${TSC_SOURCE_DIR}/../cegui-std-regex.patch"
    COMMAND "${TSC_PATCH_EXECUTABLE}" -f -p1 -i "${TSC_SOURCE_DIR}/../cegui-formatting.patch"
  LIST_SEPARATOR |
  CMAKE_ARGS ${TSC_CEGUI_PLATFORM_ARGS} -Wno-dev -DCMAKE_POLICY_VERSION_MINIMUM=3.5 "-DCMAKE_BUILD_TYPE=${_cegui_build_type}" "-DCMAKE_INSTALL_PREFIX=${TSC_BINARY_DIR}/cegui-install" -DCEGUI_BUILD_STATIC_CONFIGURATION=ON -DCEGUI_BUILD_STATIC_FACTORY_MODULE=ON -DCEGUI_BUILD_IMAGECODEC_DEVIL=OFF -DCEGUI_BUILD_IMAGECODEC_SDL2=OFF -DCEGUI_BUILD_IMAGECODEC_FREEIMAGE=OFF -DCEGUI_BUILD_IMAGECODEC_CORONA=OFF -DCEGUI_BUILD_IMAGECODEC_PVR=OFF -DCEGUI_BUILD_IMAGECODEC_SILLY=OFF -DCEGUI_BUILD_IMAGECODEC_STB=ON -DCEGUI_BUILD_IMAGECODEC_TGA=OFF -DCEGUI_BUILD_PYTHON_MODULES=OFF -DCEGUI_BUILD_LUA_GENERATOR=OFF -DCEGUI_BUILD_LUA_MODULE=OFF -DCEGUI_BUILD_XMLPARSER_EXPAT=ON -DCEGUI_BUILD_XMLPARSER_LIBXML2=OFF -DCEGUI_BUILD_XMLPARSER_RAPIDXML=OFF -DCEGUI_BUILD_XMLPARSER_XERCES=OFF -DCEGUI_BUILD_XMLPARSER_TINYXML=OFF -DCEGUI_BUILD_RENDERER_OPENGL=ON -DCEGUI_BUILD_RENDERER_OPENGL3=OFF -DCEGUI_BUILD_RENDERER_OPENGLES=OFF -DCEGUI_BUILD_RENDERER_DIRECT3D10=OFF -DCEGUI_BUILD_RENDERER_DIRECT3D11=OFF -DCEGUI_BUILD_RENDERER_DIRECT3D9=OFF -DCEGUI_BUILD_RENDERER_DIRECTFB=OFF -DCEGUI_BUILD_RENDERER_IRRLICHT=OFF -DCEGUI_BUILD_RENDERER_NULL=ON -DCEGUI_BUILD_RENDERER_OGRE=OFF -DCEGUI_SAMPLES_ENABLED=OFF -DCEGUI_BUILD_APPLICATION_TEMPLATES=OFF -DCEGUI_BUILD_TESTS=OFF -DCEGUI_WARNINGS_AS_ERRORS=OFF -DCEGUI_HAS_PCRE_REGEX=OFF
  BUILD_BYPRODUCTS ${CEGUI_LIBRARIES})

set(CEGUI_LIBRARIES ${CEGUI_LIBRARIES}
  "${EXPAT_LIBRARIES}"
  Freetype::Freetype
  ${TSC_GLEW_LIBRARIES})

# These are CEGUIBase link dependencies in its own MSVC build. Linking
# its archive by filename does not give the game that library's link interface.
if (MSVC)
  list(APPEND CEGUI_LIBRARIES winmm "$<$<CONFIG:Debug>:DbgHelp>")
endif()

set(CEGUI_INCLUDE_DIR "${TSC_BINARY_DIR}/cegui-install/include/cegui-0")
