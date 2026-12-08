if (USE_SYSTEM_MRUBY)
  find_path(MRuby_INCLUDE_DIR mruby.h)
  find_library(MRuby_LIBRARIES mruby mruby_core)

  message("-- Scripting engine enabled; found mruby at ${MRuby_LIBRARIES}")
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

  # Run minirake through the interpreter, not as a program.
  #
  # `minirake` is a Ruby script with no extension. On Linux and macOS its shebang
  # makes `./minirake` work, so this was never noticed there. On Windows the
  # generator turns it into `.\minirake` and hands it to cmd, which has no
  # shebangs and no idea what to do with an extensionless file:
  #
  #   '.\minirake' is not recognized as an internal or external command,
  #   operable program or batch file.
  #
  # That is what stopped every win64 build - and it stopped the whole ninja run,
  # so the release got no Windows installer at all. find_package(Ruby) above
  # already located an interpreter (it is REQUIRED), so name it. CMake's FindRuby
  # sets Ruby_EXECUTABLE from 3.18 and RUBY_EXECUTABLE before that, and still
  # sets the old one for compatibility; take whichever is there.
  if (DEFINED Ruby_EXECUTABLE AND Ruby_EXECUTABLE)
    set(TSC_RUBY_EXECUTABLE "${Ruby_EXECUTABLE}")
  else()
    set(TSC_RUBY_EXECUTABLE "${RUBY_EXECUTABLE}")
  endif()
  message(STATUS "Building mruby with ${TSC_RUBY_EXECUTABLE} ./minirake")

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
    BUILD_COMMAND "${TSC_RUBY_EXECUTABLE}" ./minirake
      "MRUBY_CONFIG=${TSC_SOURCE_DIR}/mruby_tsc_build_config.rb"
      "MRUBY_BUILD_DIR=${_mruby_build_dir}"
      "TSC_BUILD_TYPE=$<CONFIG>"
      "TSC_MAC_ARCHITECTURES=${TSC_MRUBY_ARCHITECTURES}" "TSC_MRUBY_TOOLCHAIN=${_mruby_toolchain}"
    BUILD_BYPRODUCTS ${MRuby_LIBRARIES}
    INSTALL_COMMAND "")

  set(MRuby_INCLUDE_DIR ${TSC_SOURCE_DIR}/../mruby/mruby/include)
endif()
