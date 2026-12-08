# Keep the staging directory itself, which is the patch step's working directory.
if (NOT IS_DIRECTORY "${source}" OR NOT IS_DIRECTORY "${destination}")
  message(FATAL_ERROR "Cannot reset the staged source at '${destination}' from '${source}'.")
endif()
file(GLOB staged_entries "${destination}/*")
if (staged_entries)
  file(REMOVE_RECURSE ${staged_entries})
endif()
file(COPY "${source}/" DESTINATION "${destination}")
