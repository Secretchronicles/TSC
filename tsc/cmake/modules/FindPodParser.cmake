# Find the pod-cpp library used by the scripting documentation generator.
find_path(PodParser_INCLUDE_DIRS NAMES pod.hpp)
find_library(PodParser_LIBRARIES NAMES pod-cpp)

include(FindPackageHandleStandardArgs)
find_package_handle_standard_args(PodParser
  REQUIRED_VARS PodParser_INCLUDE_DIRS PodParser_LIBRARIES)

if (PodParser_FOUND AND NOT TARGET PodParser::PodParser)
  add_library(PodParser::PodParser UNKNOWN IMPORTED)
  set_target_properties(PodParser::PodParser PROPERTIES
    IMPORTED_LOCATION "${PodParser_LIBRARIES}"
    INTERFACE_INCLUDE_DIRECTORIES "${PodParser_INCLUDE_DIRS}")
endif ()

mark_as_advanced(PodParser_INCLUDE_DIRS PodParser_LIBRARIES)
