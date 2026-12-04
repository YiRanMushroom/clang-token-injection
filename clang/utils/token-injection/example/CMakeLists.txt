# Native metafunctions (std::meta::native_call) with Clang: a macro library
# with functions of the text and of the structured interface, an application
# that calls them while it is compiled, and CTest checks of the results and
# of the error paths.
#
#   cmake -S . -B build -G Ninja -DCMAKE_CXX_COMPILER=<llvm-build>/bin/clang++
#   ninja -C build && ctest --test-dir build
#
# gtl/native.h and gtl/native are resource
# headers of Clang: no include directory is needed. A C++ standard library
# other than the default one goes into CMAKE_CXX_FLAGS (and its run-time
# path into CMAKE_EXE_LINKER_FLAGS); check.sh runs all of this.
cmake_minimum_required(VERSION 3.20)
project(native_macros_example CXX)

set(CMAKE_CXX_STANDARD 26)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/../cmake")
include(NativeMacros)

# The macro library: ordinary run-time code that the compiler loads. It needs
# neither reflection nor C++26.
add_library(example_macros MODULE text_macros.cpp structured.cpp wire_native.cpp
  native_eval_cxx17.cpp)
set_target_properties(example_macros PROPERTIES CXX_STANDARD 17)

set(meta_flags -freflection -ftoken-injection)
set(shader "${CMAKE_CURRENT_SOURCE_DIR}/shader.glsl")

add_executable(app main.cpp)
target_compile_options(app PRIVATE ${meta_flags})
target_compile_definitions(app PRIVATE "SHADER_PATH=\"${shader}\"")
target_native_macros(app PRIVATE example_macros)

enable_testing()
add_test(NAME app COMMAND app)
set_tests_properties(app PROPERTIES PASS_REGULAR_EXPRESSION
  "void main\\(\\) { gl_FragColor = vec4\\(1\\.0\\); }\npoint: 1 2 3\nshape: 8 2\\.5\naccessors: [^\n]*get_in[^\n]*\nfields \\(2\\): id=4 weight=0\\.5\n")

# Compile-only checks with the library: a failure of a native function is a
# compile error with its message.
separate_arguments(cxx_flags NATIVE_COMMAND "${CMAKE_CXX_FLAGS}")
set(compile ${CMAKE_CXX_COMPILER} ${cxx_flags} -std=c++26 ${meta_flags}
  "-fnative-macro-lib=$<TARGET_FILE:example_macros>"
  "-I${CMAKE_CURRENT_SOURCE_DIR}" -fsyntax-only)
set(errors "${CMAKE_CURRENT_SOURCE_DIR}/errors.cpp")

function(expect_error name case regex)
  add_test(NAME ${name} COMMAND ${compile} -DCASE=${case} "${errors}")
  set_tests_properties(${name} PROPERTIES PASS_REGULAR_EXPRESSION "${regex}")
endfunction()
expect_error(text_failure 0 "embed_file: cannot open no-such-file.glsl")
expect_error(structured_not_class 1 "reflection 'int' is not a class type")
expect_error(structured_version 2
  "needs version 99 of the structured interface; the compiler provides 4")
expect_error(structured_bad_handle 3
  "seq_at: 12345 is not a valid token sequence handle")
expect_error(structured_diagnostics 4
  "errors.cpp:20:64: warning: first argument is suspicious.*errors.cpp:20:70: error: second argument rejected.*errors.cpp:20:75: note: third argument noted")
expect_error(structured_token_error 5
  "errors.cpp:23:60: error: read_text: cannot open no-such-file.txt")

# Versions 2 and 3 of the table: these files compile iff their checks hold.
add_test(NAME structured_v2 COMMAND ${compile}
  "${CMAKE_CURRENT_SOURCE_DIR}/v2.cpp")
add_test(NAME structured_v3 COMMAND ${compile}
  "${CMAKE_CURRENT_SOURCE_DIR}/v3.cpp")
# Wire types (version 3): class values across the boundary as lists.
add_test(NAME structured_wire COMMAND ${compile}
  "${CMAKE_CURRENT_SOURCE_DIR}/wire.cpp")

# Native consteval functions (<gtl/native_eval>): native_eval_native.cpp
# (@native_consteval_implementation, the wire types of geo.hpp) is built by
# the compiler itself from source (-fnative-source=, cached in the build
# tree), or, in native_eval_prebuilt, as the library native_eval_lib;
# native_eval_cxx17.cpp, in example_macros, is plain C++17 (TIN_WIRE,
# TIN_CONSTEVAL). The gtl headers are resource headers of Clang, no -I.
set(decorator_flags -Xclang -fmetaclass -Xclang -ftoken-reflections)
add_test(NAME native_eval COMMAND ${compile} ${decorator_flags}
  "-fnative-source=${CMAKE_CURRENT_SOURCE_DIR}/native_eval_native.cpp"
  "-fnative-cache=${CMAKE_CURRENT_BINARY_DIR}/native-cache"
  "${CMAKE_CURRENT_SOURCE_DIR}/native_eval.cpp")
add_library(native_eval_lib MODULE native_eval_native.cpp)
target_compile_options(native_eval_lib PRIVATE ${meta_flags} ${decorator_flags})
add_test(NAME native_eval_prebuilt COMMAND ${compile} ${decorator_flags}
  "-fnative-macro-lib=$<TARGET_FILE:native_eval_lib>"
  "${CMAKE_CURRENT_SOURCE_DIR}/native_eval.cpp")

# read_text makes the shader a dependency of main.cpp. Ninja keeps the
# dependencies of the build in .ninja_deps, so compile once more with -MD.
add_test(NAME depfile_compile COMMAND ${compile} "-DSHADER_PATH=\"${shader}\""
  -MD -MF "${CMAKE_CURRENT_BINARY_DIR}/main.d"
  "${CMAKE_CURRENT_SOURCE_DIR}/main.cpp")
set_tests_properties(depfile_compile PROPERTIES FIXTURES_SETUP depfile)
add_test(NAME depfile COMMAND ${CMAKE_COMMAND}
  "-DDEPFILE=${CMAKE_CURRENT_BINARY_DIR}/main.d" -DNEEDLE=shader.glsl
  -P "${CMAKE_CURRENT_SOURCE_DIR}/check_depfile.cmake")
set_tests_properties(depfile PROPERTIES FIXTURES_REQUIRED depfile)
