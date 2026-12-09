# Find the complete mruby runtime, including its standard library and gems.
find_path(MRuby_INCLUDE_DIR NAMES mruby.h)
# Discard a cached core archive before looking for the full runtime. The core
# archive is only suitable for mrbc.
if (MRuby_LIBRARIES MATCHES "(^|[/\\\\])(lib)?mruby_core[.]")
  unset(MRuby_LIBRARIES)
  unset(MRuby_LIBRARIES CACHE)
endif()
find_library(MRuby_LIBRARIES NAMES mruby libmruby)

# Verify the selected library provides the scripting compiler for the target.
function(_mruby_check_runtime)
  set(CMAKE_TRY_COMPILE_TARGET_TYPE EXECUTABLE)
  if (CMAKE_BUILD_TYPE AND NOT CMAKE_TRY_COMPILE_CONFIGURATION)
    set(CMAKE_TRY_COMPILE_CONFIGURATION "${CMAKE_BUILD_TYPE}")
  endif()
  set(CMAKE_REQUIRED_INCLUDES "${MRuby_INCLUDE_DIR}")
  set(CMAKE_REQUIRED_LIBRARIES "${MRuby_LIBRARIES}")
  set(CMAKE_REQUIRED_QUIET "${MRuby_FIND_QUIETLY}")
  unset(MRuby_RUNTIME_LINKS CACHE)
  check_cxx_source_compiles([=[
    #include <mruby.h>
    #include <mruby/compile.h>
    int main() {
      mrb_state* state = mrb_open();
      if (!state)
        return 1;
      mrb_load_nstring_cxt(state, "", 0, nullptr);
      mrb_close(state);
      return 0;
    }
  ]=] MRuby_RUNTIME_LINKS)
endfunction()

if (MRuby_INCLUDE_DIR AND MRuby_LIBRARIES)
  include(CheckCXXSourceCompiles)
  _mruby_check_runtime()
endif()

include(FindPackageHandleStandardArgs)
find_package_handle_standard_args(MRuby REQUIRED_VARS
  MRuby_INCLUDE_DIR MRuby_LIBRARIES MRuby_RUNTIME_LINKS
  REASON_FAILURE_MESSAGE "Use compatible MRuby headers and a full library for the target architecture.")

if (MRuby_FOUND AND NOT TARGET MRuby::MRuby)
  add_library(MRuby::MRuby UNKNOWN IMPORTED)
  set_target_properties(MRuby::MRuby PROPERTIES
    IMPORTED_LOCATION "${MRuby_LIBRARIES}"
    INTERFACE_INCLUDE_DIRECTORIES "${MRuby_INCLUDE_DIR}")
endif()

mark_as_advanced(MRuby_INCLUDE_DIR MRuby_LIBRARIES)
