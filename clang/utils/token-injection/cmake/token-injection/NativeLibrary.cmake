# CMake support for native compile-time code in the program's project
# (recon/spec/behavior.md 4.1, "Build systems").
#
#   add_native_project(<name> SOURCE_DIR <dir>)
#     Configures and builds the native project in <dir> (a CMake project of
#     its own) for the machine that compiles, with this compiler, whatever the
#     program is compiled for. Inside it, find_package(TokenInjectionNative)
#     provides native_library(). It is built at every build of the program
#     (its own build tool decides what is out of date).
#
#   target_native_libraries(<target> <PRIVATE|PUBLIC|INTERFACE> <name>::<t>...)
#     <target> is compiled with the native library <t> of the native project
#     <name> (and the libraries <t> uses) as its native code: the native
#     project is built first, and a change in it recompiles <target>.
#
# The native project gets CMAKE_CXX_COMPILER, CMAKE_CXX_FLAGS (a standard
# library, say) and the build type, not CMAKE_CXX_COMPILER_TARGET or a
# toolchain file: the native code has the ABI of the compiler itself.

include_guard(GLOBAL)
include(ExternalProject)

set(_TI_NATIVE_CONFIG_DIR "${CMAKE_CURRENT_LIST_DIR}/../TokenInjectionNative")
get_filename_component(_TI_NATIVE_CONFIG_DIR "${_TI_NATIVE_CONFIG_DIR}" ABSOLUTE)

function(add_native_project name)
  cmake_parse_arguments(ARG "" "SOURCE_DIR" "CMAKE_ARGS" ${ARGN})
  if(NOT ARG_SOURCE_DIR)
    message(FATAL_ERROR "add_native_project(${name}): no SOURCE_DIR")
  endif()
  get_filename_component(src "${ARG_SOURCE_DIR}" ABSOLUTE)
  set(out "${CMAKE_CURRENT_BINARY_DIR}/${name}")
  set(type "${CMAKE_BUILD_TYPE}")
  if(NOT type)
    set(type Release)
  endif()
  ExternalProject_Add(${name}
    SOURCE_DIR "${src}"
    BINARY_DIR "${out}/build"
    INSTALL_DIR "${out}"
    PREFIX "${out}/ep"
    CMAKE_ARGS
      "-DCMAKE_CXX_COMPILER=${CMAKE_CXX_COMPILER}"
      "-DCMAKE_CXX_FLAGS=${CMAKE_CXX_FLAGS}"
      "-DCMAKE_BUILD_TYPE=${type}"
      "-DCMAKE_INSTALL_PREFIX=<INSTALL_DIR>"
      "-DTokenInjectionNative_DIR=${_TI_NATIVE_CONFIG_DIR}"
      ${ARG_CMAKE_ARGS}
    BUILD_ALWAYS TRUE
    INSTALL_BYPRODUCTS "${out}/native.stamp"
    USES_TERMINAL_BUILD TRUE)
  set_target_properties(${name} PROPERTIES TI_NATIVE_PROJECT_DIR "${out}")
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
    get_target_property(out ${proj} TI_NATIVE_PROJECT_DIR)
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
        cmake_language(DEFER CALL _ti_native_object_depends
                       [[${target}]] [[${out}/native.stamp]])")
    endif()
  endforeach()
endfunction()

function(_ti_native_object_depends target stamp)
  get_target_property(srcs ${target} SOURCES)
  foreach(s IN LISTS srcs)
    if(NOT s MATCHES "\\$<")
      set_property(SOURCE "${s}" TARGET_DIRECTORY ${target}
                   APPEND PROPERTY OBJECT_DEPENDS "${stamp}")
    endif()
  endforeach()
endfunction()
