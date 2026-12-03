# Check of target_native_macros (run check.sh): a macro library called from
# app through the test client of Clang (-fti-test-hooks), so that no
# std::meta::native_call is needed.
cmake_minimum_required(VERSION 3.20)
project(native_macros_check C CXX)

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/..")
include(NativeMacros)

set(SUFFIX "" CACHE STRING "appended by the macro (check.sh changes it)")
add_library(case_macros MODULE macros.c)
target_compile_definitions(case_macros PRIVATE "MACRO_SUFFIX=\"${SUFFIX}\"")

add_executable(app main.cpp)
target_compile_options(app PRIVATE -std=c++26 "SHELL:-Xclang -fti-test-hooks")
target_native_macros(app PRIVATE case_macros)
