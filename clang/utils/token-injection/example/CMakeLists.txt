# An example of native compile-time code (recon/spec/behavior.md 4.1):
# the module geo is native code; app calls geo::area at compile time.
#
#   cmake -G Ninja -DCMAKE_CXX_COMPILER=<this clang++> -S . -B build
#   cmake --build build && ./build/app
cmake_minimum_required(VERSION 3.20)
project(native_example CXX)

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/../cmake")
include(NativeLibrary)

add_native_library(geo FILES geo.cppm)

add_executable(app main.cpp)
target_compile_options(app PRIVATE -std=c++26 -freflection -ftoken-injection
                                   -fdecorators)
target_native_libraries(app PRIVATE geo)
