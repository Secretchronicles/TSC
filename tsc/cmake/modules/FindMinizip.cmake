# Find the classic Minizip library used by CEGUI's resource provider.
find_package(PkgConfig QUIET)
if (PkgConfig_FOUND)
  pkg_check_modules(PC_Minizip QUIET minizip)
endif()

find_path(Minizip_INCLUDE_DIR minizip/unzip.h HINTS ${PC_Minizip_INCLUDE_DIRS})
if (NOT Minizip_INCLUDE_DIR)
  # Classic Minizip is also installed with its headers directly under include.
  find_path(Minizip_INCLUDE_DIR unzip.h HINTS ${PC_Minizip_INCLUDE_DIRS})
endif()
find_library(Minizip_LIBRARY NAMES minizip HINTS ${PC_Minizip_LIBRARY_DIRS})
find_package(ZLIB QUIET)

include(FindPackageHandleStandardArgs)
find_package_handle_standard_args(Minizip REQUIRED_VARS
  Minizip_INCLUDE_DIR Minizip_LIBRARY ZLIB_FOUND)

if (Minizip_FOUND AND NOT TARGET Minizip::Minizip)
  add_library(Minizip::Minizip UNKNOWN IMPORTED)
  set_target_properties(Minizip::Minizip PROPERTIES
    IMPORTED_LOCATION "${Minizip_LIBRARY}"
    INTERFACE_INCLUDE_DIRECTORIES "${Minizip_INCLUDE_DIR}"
    INTERFACE_LINK_LIBRARIES ZLIB::ZLIB)
endif()

mark_as_advanced(Minizip_INCLUDE_DIR Minizip_LIBRARY)
