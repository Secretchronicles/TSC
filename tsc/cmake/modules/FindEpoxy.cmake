# Find libepoxy for the OpenGL renderer in static CEGUI installations.
find_package(PkgConfig QUIET)
if (PkgConfig_FOUND)
  pkg_check_modules(PC_Epoxy QUIET epoxy)
endif()

find_path(Epoxy_INCLUDE_DIR NAMES epoxy/gl.h HINTS ${PC_Epoxy_INCLUDE_DIRS})
find_library(Epoxy_LIBRARY NAMES epoxy epoxy_0 HINTS ${PC_Epoxy_LIBRARY_DIRS})

include(FindPackageHandleStandardArgs)
find_package_handle_standard_args(Epoxy REQUIRED_VARS Epoxy_INCLUDE_DIR Epoxy_LIBRARY)

if (Epoxy_FOUND AND NOT TARGET Epoxy::Epoxy)
  add_library(Epoxy::Epoxy UNKNOWN IMPORTED)
  set_target_properties(Epoxy::Epoxy PROPERTIES
    IMPORTED_LOCATION "${Epoxy_LIBRARY}"
    INTERFACE_INCLUDE_DIRECTORIES "${Epoxy_INCLUDE_DIR}"
    INTERFACE_LINK_LIBRARIES "${CMAKE_DL_LIBS}")
endif()

mark_as_advanced(Epoxy_INCLUDE_DIR Epoxy_LIBRARY)
