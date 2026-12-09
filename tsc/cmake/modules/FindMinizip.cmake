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

# An unrelated unzip header or a Minizip library without the classic API
# is unusable by CEGUI. Test the final link, including the static zlib dependency.
function(_minizip_check_classic_api)
  set(CMAKE_TRY_COMPILE_TARGET_TYPE EXECUTABLE)
  set(CMAKE_REQUIRED_INCLUDES "${Minizip_INCLUDE_DIR}")
  set(CMAKE_REQUIRED_LIBRARIES "${Minizip_LIBRARY}" ZLIB::ZLIB)
  set(CMAKE_REQUIRED_QUIET "${Minizip_FIND_QUIETLY}")
  if (EXISTS "${Minizip_INCLUDE_DIR}/minizip/unzip.h")
    set(header minizip/unzip.h)
  else()
    set(header unzip.h)
  endif()
  unset(Minizip_CLASSIC_API_LINKS CACHE)
  check_c_source_compiles("
    #include <${header}>
    int main(void) {
      unzFile archive = unzOpen(\"test.zip\");
      return archive ? unzClose(archive) : 0;
    }" Minizip_CLASSIC_API_LINKS)
endfunction()

if (Minizip_INCLUDE_DIR AND Minizip_LIBRARY AND ZLIB_FOUND)
  include(CheckCSourceCompiles)
  _minizip_check_classic_api()
endif()

include(FindPackageHandleStandardArgs)
find_package_handle_standard_args(Minizip REQUIRED_VARS
  Minizip_INCLUDE_DIR Minizip_LIBRARY ZLIB_FOUND Minizip_CLASSIC_API_LINKS)

if (Minizip_FOUND AND NOT TARGET Minizip::Minizip)
  add_library(Minizip::Minizip UNKNOWN IMPORTED)
  set_target_properties(Minizip::Minizip PROPERTIES
    IMPORTED_LOCATION "${Minizip_LIBRARY}"
    INTERFACE_INCLUDE_DIRECTORIES "${Minizip_INCLUDE_DIR}"
    INTERFACE_LINK_LIBRARIES ZLIB::ZLIB)
endif()

mark_as_advanced(Minizip_INCLUDE_DIR Minizip_LIBRARY)
