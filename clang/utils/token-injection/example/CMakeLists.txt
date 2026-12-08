# An example of native compile-time code (recon/spec/behavior.md 4.1):
# native/ is the native project (geo, which uses mathlib); app calls
# geo::perimeter at compile time.
#
#   cmake -G Ninja -DCMAKE_CXX_COMPILER=<this clang++> -S . -B build
#   cmake --build build && ./build/app
cmake_minimum_required(VERSION 3.28)
project(native_example CXX)

# From an installed compiler: include(<prefix>/lib/cmake/token-injection/NativeLibrary.cmake).
list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/../cmake/token-injection")
include(NativeLibrary)

# The native project is configured by its preset (native/CMakePresets.json).
set(NATIVE_PRESET default CACHE STRING "configure preset of native/")
add_native_project(native_code SOURCE_DIR native PRESET ${NATIVE_PRESET})

add_executable(app main.cpp)
target_compile_options(app PRIVATE -std=c++26 -freflection -ftoken-injection
                                   -fdecorators)
target_native_libraries(app PRIVATE native_code::geo)
