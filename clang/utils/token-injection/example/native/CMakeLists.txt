# The native project: built for the machine that compiles, loaded by the
# compiler while it compiles the program. How it is built (compiler, target)
# is said by CMakePresets.json.
cmake_minimum_required(VERSION 3.28)
project(geo_native CXX)
find_package(gcpp REQUIRED)                               # provides native_library()

add_library(mathlib SHARED)
target_sources(mathlib PUBLIC FILE_SET CXX_MODULES FILES mathlib.cppm)

add_library(geo SHARED)
target_sources(geo PUBLIC FILE_SET CXX_MODULES FILES geo.cppm)   # geo.cppm imports mathlib
target_link_libraries(geo PRIVATE mathlib)
native_library(geo)                                      # geo is native code for the compiler
