if (USE_SYSTEM_MRUBY)
  find_package(MRuby REQUIRED)
  set(MRuby_LIBRARIES MRuby::MRuby)
else()
  message("-- Scripting engine enabled: building mruby statically")

  # mruby requires gperf, Bison and ruby to compile.
  find_package(BISON REQUIRED)
  find_package(Ruby REQUIRED)

  find_program(GPERF gperf)
  if (GPERF)
    message(STATUS "Found gperf: ${GPERF}")
  else()
    message(SEND_ERROR "gperf not found")
  endif()

  set(_mruby_build_dir "${TSC_BINARY_DIR}/mruby/build")
  set(_mruby_suffix ".a")
  set(_mruby_toolchain "")
  if (MSVC)
    # The Debug and Release imports must retain their own CRT settings.
    set(_mruby_build_dir "${_mruby_build_dir}/$<CONFIG>")
    set(_mruby_suffix ".lib")
    set(_mruby_toolchain visualcpp)
  endif()
  set(MRuby_LIBRARIES
    "${_mruby_build_dir}/host/lib/libmruby${_mruby_suffix}"
    "${_mruby_build_dir}/host/lib/libmruby_core${_mruby_suffix}")

  # MRuby's minirake delegates to rake on PATH, which may use another Ruby.
  # Resolve the selected interpreter's Rake gem and run it with that Ruby.
  execute_process(
    COMMAND "${Ruby_EXECUTABLE}" -rrubygems -e "puts Gem.bin_path('rake', 'rake')"
    RESULT_VARIABLE _mruby_rake_result
    OUTPUT_VARIABLE _mruby_rake
    OUTPUT_STRIP_TRAILING_WHITESPACE
    ERROR_QUIET)
  if (NOT _mruby_rake_result STREQUAL "0" OR NOT EXISTS "${_mruby_rake}")
    message(FATAL_ERROR "The Ruby interpreter '${Ruby_EXECUTABLE}' needs the Rake gem to build MRuby.")
  endif()
  message(STATUS "Building mruby with ${Ruby_EXECUTABLE} ${_mruby_rake}")

  # The Ruby interpreter can run on a different architecture than the game.
  string(REPLACE ";" "," TSC_MRUBY_ARCHITECTURES "${CMAKE_OSX_ARCHITECTURES}")
  ExternalProject_Add(
    mruby
    DOWNLOAD_COMMAND ${CMAKE_COMMAND} -E copy_directory "${TSC_SOURCE_DIR}/../mruby/mruby" "${TSC_BINARY_DIR}/mruby"
    PATCH_COMMAND ${CMAKE_COMMAND} -E copy
      "${TSC_SOURCE_DIR}/../mruby/mruby/tasks/toolchains/gcc.rake" "<SOURCE_DIR>/tasks/toolchains/gcc.rake"
      COMMAND "${TSC_PATCH_EXECUTABLE}" -p1 -i "${TSC_SOURCE_DIR}/../mruby-werror.patch"
    SOURCE_DIR "${TSC_BINARY_DIR}/mruby"
    CONFIGURE_COMMAND ""
    BUILD_IN_SOURCE 1
    BUILD_COMMAND "${Ruby_EXECUTABLE}" "${_mruby_rake}"
      "MRUBY_CONFIG=${TSC_SOURCE_DIR}/mruby_tsc_build_config.rb"
      "MRUBY_BUILD_DIR=${_mruby_build_dir}"
      "TSC_MRUBY_YACC=${BISON_EXECUTABLE}"
      "TSC_MRUBY_GPERF=${GPERF}"
      "TSC_BUILD_TYPE=$<CONFIG>"
      "TSC_MAC_ARCHITECTURES=${TSC_MRUBY_ARCHITECTURES}" "TSC_MRUBY_TOOLCHAIN=${_mruby_toolchain}"
    BUILD_BYPRODUCTS ${MRuby_LIBRARIES}
    INSTALL_COMMAND "")

  set(MRuby_INCLUDE_DIR ${TSC_SOURCE_DIR}/../mruby/mruby/include)
endif()
