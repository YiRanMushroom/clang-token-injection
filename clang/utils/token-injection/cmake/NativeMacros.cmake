# Native metafunctions (std::meta::native_call) for CMake, with Clang.
#
#   list(APPEND CMAKE_MODULE_PATH <llvm-project>/clang/utils/token-injection/cmake)
#   include(NativeMacros)
#   add_library(my_macros MODULE macros.cpp)
#   add_executable(app main.cpp)
#   target_native_macros(app PRIVATE my_macros)
#
# target_native_macros(<target> <PRIVATE|PUBLIC|INTERFACE> <macro-lib>...)
#
# Each <macro-lib> is a MODULE or SHARED library target. It is loaded into
# the compiler's process, so it must be built for the host (the same as the
# target unless cross-compiling). Its functions have the text interface
#   std::meta::native_result fn(const char *);
# or the structured interface of <token_injection_native.h> (a resource
# header of Clang; a library built by another compiler needs Clang's
# resource include directory, `clang -print-resource-dir`/include). Mark
# them TIN_EXPORT: an extern "C" function is looked up by its plain name, any
# other by its mangled name.
#
# The call
#   - adds -fnative-macro-lib=$<TARGET_FILE:lib> to the compile options of
#     <target> (and of its consumers for PUBLIC and INTERFACE);
#   - makes <target> build after the libraries (not for INTERFACE);
#   - makes the sources of <target> recompile when a library is relinked
#     (not for INTERFACE): through a stamp file touched after each relink.
#     Clang also lists each loaded library in its dependency output (-MD),
#     so generators that read depfiles recompile without the stamp too.
#
# MinGW: the libraries are linked with -static, so that they carry their own
# runtime libraries instead of loading whichever ones the compiler process
# would find on PATH.

function(target_native_macros target scope)
  if(NOT scope MATCHES "^(PRIVATE|PUBLIC|INTERFACE)$")
    message(FATAL_ERROR
      "target_native_macros(${target} ${scope} ...): the second argument must "
      "be PRIVATE, PUBLIC or INTERFACE")
  endif()
  set(libs ${ARGN})
  set(files)
  foreach(lib IN LISTS libs)
    target_compile_options(${target} ${scope}
      "-fnative-macro-lib=$<TARGET_FILE:${lib}>")
    list(APPEND files "$<TARGET_FILE:${lib}>")
    if(MINGW)
      target_link_options(${lib} PRIVATE -static)
    endif()
  endforeach()
  if(scope STREQUAL "INTERFACE")
    return()
  endif()

  # OBJECT_DEPENDS takes files, not targets: one stamp per target stands for
  # its libraries and is touched whenever one of them is relinked.
  set(stamp "${CMAKE_CURRENT_BINARY_DIR}/${target}.native-macros.stamp")
  add_custom_command(OUTPUT "${stamp}"
    COMMAND "${CMAKE_COMMAND}" -E touch "${stamp}"
    DEPENDS ${libs} ${files}
    COMMENT "Native macro libraries of ${target} changed"
    VERBATIM)
  add_custom_target(${target}-native-macros DEPENDS "${stamp}")
  add_dependencies(${target} ${target}-native-macros)
  get_target_property(srcs ${target} SOURCES)
  set_property(SOURCE ${srcs} TARGET_DIRECTORY ${target}
    APPEND PROPERTY OBJECT_DEPENDS "${stamp}")
endfunction()
