# Use the same dependency prefixes at install time as at configure time.
foreach(_tsc_prefix IN LISTS TSC_RUNTIME_PREFIXES)
  if (TSC_RUNTIME_DEBUG AND IS_DIRECTORY "${_tsc_prefix}/debug/bin")
    list(APPEND TSC_RUNTIME_SEARCH_PATHS "${_tsc_prefix}/debug/bin")
  endif()
  if (IS_DIRECTORY "${_tsc_prefix}/bin")
    list(APPEND TSC_RUNTIME_SEARCH_PATHS "${_tsc_prefix}/bin")
  endif()
endforeach()

# Run at install time, when the executable and its DLLs are available.
file(TO_CMAKE_PATH "$ENV{PATH}" _tsc_runtime_path)
list(APPEND TSC_RUNTIME_SEARCH_PATHS ${_tsc_runtime_path})
# vcpkg can add its debug prefix directly to CMAKE_PREFIX_PATH even for
# Release. Use the same app-local DLLs for imports from external modules.
get_filename_component(_tsc_app_dir "${TSC_RUNTIME_EXECUTABLE}" DIRECTORY)
list(PREPEND TSC_RUNTIME_SEARCH_PATHS "${_tsc_app_dir}")
if(NOT TSC_RUNTIME_DEBUG)
  list(FILTER TSC_RUNTIME_SEARCH_PATHS EXCLUDE REGEX "/[Dd][Ee][Bb][Uu][Gg]/[Bb][Ii][Nn]/?$")
endif()
list(REMOVE_DUPLICATES TSC_RUNTIME_SEARCH_PATHS)

set(_tsc_modules)
if (TSC_RUNTIME_MODULE)
  find_file(_tsc_module_path NAMES "${TSC_RUNTIME_MODULE}" PATHS ${TSC_RUNTIME_SEARCH_PATHS} NO_DEFAULT_PATH)
  if (NOT _tsc_module_path)
    message(FATAL_ERROR "Cannot find the CEGUI runtime module ${TSC_RUNTIME_MODULE}")
  endif()
  list(APPEND _tsc_modules "${_tsc_module_path}")
endif()

# Normalize Windows DLL paths before filtering them on CMake 4.3 and newer.
# Keep both separators in the regex for earlier CMake versions.
if(POLICY CMP0207)
  cmake_policy(SET CMP0207 NEW)
endif()
file(GET_RUNTIME_DEPENDENCIES
  EXECUTABLES "${TSC_RUNTIME_EXECUTABLE}"
  MODULES ${_tsc_modules}
  DIRECTORIES ${TSC_RUNTIME_SEARCH_PATHS}
  # API-set names are virtual imports resolved by the Windows loader.
  PRE_EXCLUDE_REGEXES "^(api|ext)-ms-win-"
  POST_EXCLUDE_REGEXES "[/\\\\](System32|system32|SysWOW64|syswow64)[/\\\\]"
  RESOLVED_DEPENDENCIES_VAR _tsc_dlls
  UNRESOLVED_DEPENDENCIES_VAR _tsc_missing_dlls)
if (_tsc_missing_dlls)
  list(JOIN _tsc_missing_dlls ", " _tsc_missing)
  message(FATAL_ERROR "Missing DLLs for ${TSC_RUNTIME_EXECUTABLE}: ${_tsc_missing}")
endif()

list(APPEND _tsc_dlls ${_tsc_modules})
if (_tsc_dlls)
  file(INSTALL DESTINATION "${CMAKE_INSTALL_PREFIX}/${TSC_RUNTIME_BINDIR}" TYPE FILE FILES ${_tsc_dlls})
endif()
