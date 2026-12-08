# Find the complete mruby runtime, including its standard library and gems.
find_path(MRuby_INCLUDE_DIR NAMES mruby.h)
# Discard a cached core archive before looking for the full runtime. The core
# archive is only suitable for mrbc.
if (MRuby_LIBRARIES MATCHES "(^|[/\\\\])(lib)?mruby_core[.]")
  unset(MRuby_LIBRARIES)
  unset(MRuby_LIBRARIES CACHE)
endif()
find_library(MRuby_LIBRARIES NAMES mruby libmruby)

include(FindPackageHandleStandardArgs)
find_package_handle_standard_args(MRuby REQUIRED_VARS MRuby_INCLUDE_DIR MRuby_LIBRARIES)

if (MRuby_FOUND AND NOT TARGET MRuby::MRuby)
  add_library(MRuby::MRuby UNKNOWN IMPORTED)
  set_target_properties(MRuby::MRuby PROPERTIES
    IMPORTED_LOCATION "${MRuby_LIBRARIES}"
    INTERFACE_INCLUDE_DIRECTORIES "${MRuby_INCLUDE_DIR}")
endif()

mark_as_advanced(MRuby_INCLUDE_DIR MRuby_LIBRARIES)
