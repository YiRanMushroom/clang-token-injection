# gcpp: the program's side of native compile-time code (recon/spec/behavior.md
# 4.1, "Build systems"); included by gcppConfig.cmake.
#
#   add_native_project(<name> SOURCE_DIR <dir> [PRESET <preset>])
#     Configures and builds the native project in <dir> (a CMake project of
#     its own) as `cmake --preset <preset>` there would (default: the preset
#     "default" of <dir>/CMakePresets.json or CMakeUserPresets.json). The
#     preset alone says how the native code is built: generator, compiler,
#     target, toolchain file, flags. This project passes only where the build
#     goes, where its output is installed, and gcpp_DIR (for find_package(gcpp)
#     there). The native project is built at every build of the program (its
#     own build tool decides what is out of date). The native project is
#     configured with CMAKE_EXPORT_COMPILE_COMMANDS=ON in its environment (a
#     default its preset may override); when this project exports compile
#     commands, the native project's are merged into
#     ${CMAKE_BINARY_DIR}/compile_commands.json after each native build, so
#     that clangd finds both in one file.
#
#   target_native_libraries(<target> <PRIVATE|PUBLIC|INTERFACE> <name>::<t>...)
#     <target> is compiled with the native library <t> of the native project
#     <name> (and the libraries <t> uses) as its native code: the native
#     project is built first, and a change in it recompiles <target>.

include_guard(GLOBAL)
include(ExternalProject)

set(_GCPP_DIR "${CMAKE_CURRENT_LIST_DIR}")

# Whether <src>'s preset files define the configure preset <preset>; files that
# include others are left to cmake itself.
function(_gcpp_native_check_preset name src preset)
  set(files)
  foreach(f CMakePresets.json CMakeUserPresets.json)
    if(NOT EXISTS "${src}/${f}")
      continue()
    endif()
    list(APPEND files "${src}/${f}")
    file(READ "${src}/${f}" json)
    string(JSON inc ERROR_VARIABLE err GET "${json}" include)
    if(NOT err)
      return()
    endif()
    string(JSON n ERROR_VARIABLE err LENGTH "${json}" configurePresets)
    if(err)
      continue()
    endif()
    math(EXPR last "${n} - 1")
    foreach(i RANGE ${last})
      string(JSON pn GET "${json}" configurePresets ${i} name)
      if(pn STREQUAL preset)
        return()
      endif()
    endforeach()
  endforeach()
  if(NOT files)
    message(FATAL_ERROR "add_native_project(${name}): ${src}/CMakePresets.json "
      "does not exist; it must define the configure preset \"${preset}\"")
  endif()
  message(FATAL_ERROR "add_native_project(${name}): no configure preset "
    "\"${preset}\" in ${src}/CMakePresets.json or CMakeUserPresets.json")
endfunction()

function(add_native_project name)
  cmake_parse_arguments(ARG "" "SOURCE_DIR;PRESET" "" ${ARGN})
  if(NOT ARG_SOURCE_DIR)
    message(FATAL_ERROR "add_native_project(${name}): no SOURCE_DIR")
  endif()
  if(NOT ARG_PRESET)
    set(ARG_PRESET default)
  endif()
  get_filename_component(src "${ARG_SOURCE_DIR}" ABSOLUTE)
  _gcpp_native_check_preset(${name} "${src}" "${ARG_PRESET}")
  set(out "${CMAKE_CURRENT_BINARY_DIR}/${name}")
  set(bin "${out}/build")
  ExternalProject_Add(${name}
    SOURCE_DIR "${src}"
    BINARY_DIR "${bin}"
    INSTALL_DIR "${out}"
    PREFIX "${out}/ep"
    CONFIGURE_COMMAND "${CMAKE_COMMAND}" -E env CMAKE_EXPORT_COMPILE_COMMANDS=ON
      "${CMAKE_COMMAND}" -S "${src}" -B "${bin}"
      --preset "${ARG_PRESET}"
      "-DCMAKE_INSTALL_PREFIX=${out}"
      "-Dgcpp_DIR=${_GCPP_DIR}"
    BUILD_COMMAND "${CMAKE_COMMAND}" --build "${bin}"
    INSTALL_COMMAND "${CMAKE_COMMAND}" --install "${bin}" --prefix "${out}"
    BUILD_ALWAYS TRUE
    INSTALL_BYPRODUCTS "${out}/native.stamp"
    USES_TERMINAL_BUILD TRUE)
  if(CMAKE_EXPORT_COMPILE_COMMANDS)
    ExternalProject_Add_Step(${name} merge_compile_commands
      COMMAND "${CMAKE_COMMAND}"
        "-DOUTER=${CMAKE_BINARY_DIR}/compile_commands.json"
        "-DINNER=${bin}/compile_commands.json"
        "-DSTATE=${out}/merged-compile-commands.txt"
        -P "${_GCPP_DIR}/gcppMergeCompileCommands.cmake"
      DEPENDEES install
      ALWAYS TRUE)
  endif()
  # A changed preset configures again.
  foreach(f CMakePresets.json CMakeUserPresets.json)
    if(EXISTS "${src}/${f}")
      ExternalProject_Add_StepDependencies(${name} configure "${src}/${f}")
    endif()
  endforeach()
  set_target_properties(${name} PROPERTIES GCPP_NATIVE_PROJECT_DIR "${out}")
endfunction()

function(target_native_libraries target)
  set(scope PRIVATE)
  foreach(a IN LISTS ARGN)
    if(a MATCHES "^(PRIVATE|PUBLIC|INTERFACE)$")
      set(scope ${a})
      continue()
    endif()
    if(NOT a MATCHES "^(.+)::(.+)$")
      message(FATAL_ERROR
        "target_native_libraries(${target}): ${a} is not <native project>::<library>")
    endif()
    set(proj ${CMAKE_MATCH_1})
    set(lib ${CMAKE_MATCH_2})
    if(NOT TARGET ${proj})
      message(FATAL_ERROR
        "target_native_libraries(${target}): no native project ${proj} (add_native_project)")
    endif()
    get_target_property(out ${proj} GCPP_NATIVE_PROJECT_DIR)
    if(NOT out)
      message(FATAL_ERROR
        "target_native_libraries(${target}): ${proj} is not a native project")
    endif()
    target_compile_options(${target} ${scope} "@${out}/${lib}.rsp")
    add_dependencies(${target} ${proj})
    if(NOT scope STREQUAL "INTERFACE")
      # Once the directory is read, every source of <target> depends on the
      # stamp: a change in the native code recompiles them.
      cmake_language(EVAL CODE "
        cmake_language(DEFER CALL _gcpp_native_object_depends
                       [[${target}]] [[${out}/native.stamp]])")
    endif()
  endforeach()
endfunction()

function(_gcpp_native_object_depends target stamp)
  get_target_property(srcs ${target} SOURCES)
  foreach(s IN LISTS srcs)
    if(NOT s MATCHES "\\$<")
      set_property(SOURCE "${s}" TARGET_DIRECTORY ${target}
                   APPEND PROPERTY OBJECT_DEPENDS "${stamp}")
    endif()
  endforeach()
endfunction()
