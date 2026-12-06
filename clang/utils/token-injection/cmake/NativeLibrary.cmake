# CMake support for native compile-time code (token injection,
# recon/spec/behavior.md 4.1, "Build systems").
#
#   add_native_library(<name> FILES <module interface units...>)
#     Declares the native code <name>: its module interface units are
#     precompiled into module files and built into a shared library, both
#     for the machine that compiles (the host). <name> is a target of its own;
#     target_native_compile_options(<name> <options...>) adds options to its
#     compiles, and the properties NATIVE_INCLUDE_DIRECTORIES,
#     NATIVE_COMPILE_DEFINITIONS and NATIVE_LINK_LIBRARIES are used too.
#
#   target_native_libraries(<target> <PRIVATE|PUBLIC|INTERFACE> <name>...)
#     <target> is compiled with the native code <name>: it gets
#     -fnative-module-file= for each module file and -fnative-macro-lib= for
#     the library, and the native code is built first.
#
# The compiler is CMAKE_CXX_COMPILER (this compiler), without the options that
# select another target: the module files and the library have the host ABI.

include_guard(GLOBAL)

function(add_native_library name)
  cmake_parse_arguments(ARG "" "" "FILES" ${ARGN})
  if(NOT ARG_FILES)
    message(FATAL_ERROR "add_native_library(${name}): no FILES")
  endif()
  set(dir "${CMAKE_CURRENT_BINARY_DIR}/${name}.native")
  file(MAKE_DIRECTORY "${dir}")
  # The options of the target, from its NATIVE_* properties.
  add_custom_target(${name})
  set(opts "$<TARGET_PROPERTY:${name},NATIVE_COMPILE_OPTIONS>")
  set(incs "$<TARGET_PROPERTY:${name},NATIVE_INCLUDE_DIRECTORIES>")
  set(defs "$<TARGET_PROPERTY:${name},NATIVE_COMPILE_DEFINITIONS>")
  set(flags
    "$<$<BOOL:${opts}>:${opts}>"
    "$<$<BOOL:${incs}>:-I$<JOIN:${incs},$<SEMICOLON>-I>>"
    "$<$<BOOL:${defs}>:-D$<JOIN:${defs},$<SEMICOLON>-D>>")
  # CMAKE_CXX_FLAGS apply too (a toolchain or a standard library, say).
  separate_arguments(std UNIX_COMMAND "${CMAKE_CXX_FLAGS}")
  list(APPEND std -std=c++26)
  set(pcms)
  set(objs)
  foreach(f IN LISTS ARG_FILES)
    get_filename_component(src "${f}" ABSOLUTE)
    get_filename_component(base "${f}" NAME_WE)
    set(pcm "${dir}/${base}.pcm")
    set(obj "${dir}/${base}.o")
    # Module files of earlier FILES may be imported by later ones.
    set(prev)
    foreach(p IN LISTS pcms)
      list(APPEND prev "-fmodule-file=${p}")
    endforeach()
    add_custom_command(OUTPUT "${pcm}"
      COMMAND "${CMAKE_CXX_COMPILER}" ${std} -freflection -ftoken-injection
              -fdecorators ${flags} ${prev} --precompile "${src}" -o "${pcm}"
      DEPENDS "${src}" ${pcms}
      COMMAND_EXPAND_LISTS VERBATIM
      COMMENT "Precompiling native module ${f}")
    add_custom_command(OUTPUT "${obj}"
      COMMAND "${CMAKE_CXX_COMPILER}" ${std} -freflection -ftoken-injection
              -fdecorators -fPIC ${flags} ${prev} -c "${pcm}" -o "${obj}"
      DEPENDS "${pcm}"
      COMMAND_EXPAND_LISTS VERBATIM
      COMMENT "Compiling native module ${f}")
    list(APPEND pcms "${pcm}")
    list(APPEND objs "${obj}")
  endforeach()
  if(WIN32)
    set(lib "${dir}/${name}.dll")
  else()
    set(lib "${dir}/lib${name}.so")
  endif()
  set(libs "$<TARGET_PROPERTY:${name},NATIVE_LINK_LIBRARIES>")
  add_custom_command(OUTPUT "${lib}"
    COMMAND "${CMAKE_CXX_COMPILER}" ${std} -shared ${objs} "$<$<BOOL:${libs}>:${libs}>"
            -o "${lib}"
    DEPENDS ${objs}
    COMMAND_EXPAND_LISTS VERBATIM
    COMMENT "Linking native library ${name}")
  add_custom_target(${name}_build ALL DEPENDS "${lib}" ${pcms})
  add_dependencies(${name} ${name}_build)
  set_target_properties(${name} PROPERTIES
    NATIVE_MODULE_FILES "${pcms}"
    NATIVE_LIBRARY "${lib}")
endfunction()

# Options for the compiles of a native library.
function(target_native_compile_options name)
  set_property(TARGET ${name} APPEND PROPERTY NATIVE_COMPILE_OPTIONS ${ARGN})
endfunction()

function(target_native_libraries target)
  set(scope PRIVATE)
  foreach(a IN LISTS ARGN)
    if(a MATCHES "^(PRIVATE|PUBLIC|INTERFACE)$")
      set(scope ${a})
      continue()
    endif()
    get_target_property(pcms ${a} NATIVE_MODULE_FILES)
    get_target_property(lib ${a} NATIVE_LIBRARY)
    if(NOT lib)
      message(FATAL_ERROR
        "target_native_libraries(${target}): ${a} is not a native library")
    endif()
    set(opts)
    foreach(p IN LISTS pcms)
      list(APPEND opts "-fnative-module-file=${p}")
    endforeach()
    list(APPEND opts "-fnative-macro-lib=${lib}")
    target_compile_options(${target} ${scope} ${opts})
    add_dependencies(${target} ${a})
  endforeach()
endfunction()
