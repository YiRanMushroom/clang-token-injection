# An example of native code (recon/spec/behavior.md 4.5): geo is a module with
# a target version and a native version. app calls geo::perimeter at compile
# time; the call runs geo's native version inside the compiler, which uses the
# ordinary shared library mathc. units has both versions too; main.cpp and
# rec's native code import its target version. rec's native code imports geo
# and calls geo::perimeter in constant evaluation, which runs geo's native
# library. geohelp and tally are plain modules of geo; geo's native code
# imports geohelp, compiled for the native machine.
#
#   cmake -G Ninja -DCMAKE_CXX_COMPILER=<package>/bin/clang++ -S . -B build
#   cmake --build build && ./build/app
#
# gcpp is found with the package's bin directory on the PATH, or with
# -DCMAKE_PREFIX_PATH=<package>.
cmake_minimum_required(VERSION 3.28)
project(native_example CXX)
find_package(gcpp REQUIRED)

# Ordinary C++, used by the native code.
add_library(mathc SHARED mathc/mathc.cpp)
set_target_properties(mathc PROPERTIES WINDOWS_EXPORT_ALL_SYMBOLS ON)

# What the native builds of the targets linking it use.
add_library(native_cfg INTERFACE)
target_native_compile_definitions(native_cfg INTERFACE GEO_UNIT=1)
target_native_link_libraries(native_cfg INTERFACE mathc)

add_library(geo STATIC)
target_sources(geo PUBLIC FILE_SET CXX_MODULES FILES geo.cppm tally.cppm geohelp.cppm)
target_sources(geo PRIVATE geo_impl.cpp)
target_link_libraries(geo PUBLIC gcpp::gcpp native_cfg)

add_executable(app main.cpp)
target_sources(app PRIVATE FILE_SET CXX_MODULES FILES units.cppm rec.cppm)
target_link_libraries(app PRIVATE geo)
