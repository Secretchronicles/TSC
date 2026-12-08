# Find the include root for the header-only GLM library.
find_path(GLM_HEADER NAMES glm/glm.hpp)

# Check cached or user-provided paths too. CEGUI includes glm/glm.hpp.
if (NOT EXISTS "${GLM_HEADER}/glm/glm.hpp")
  set(GLM_HEADER GLM_HEADER-NOTFOUND)
endif()

include(FindPackageHandleStandardArgs)
find_package_handle_standard_args(GLM REQUIRED_VARS GLM_HEADER)
mark_as_advanced(GLM_HEADER)
