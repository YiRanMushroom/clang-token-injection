# An example of native compile-time code (recon/spec/behavior.md 4.1):
# native/ is the native project (geo, which uses mathlib); app calls
# geo::perimeter at compile time.
#
#   cmake -G Ninja -DCMAKE_CXX_COMPILER=<package>/bin/clang++ -S . -B build
#   cmake --build build && ./build/app
#
# gcpp is found with the package's bin directory on the PATH, or with
# -DCMAKE_PREFIX_PATH=<package>. On Windows the native code is built for the
# Microsoft ABI (preset default; -DNATIVE_PRESET=mingw for the mingw target),
# on Linux with the preset linux.
cmake_minimum_required(VERSION 3.28)
project(native_example CXX)
find_package(gcpp REQUIRED)

if(CMAKE_HOST_WIN32)
  set(preset default)
else()
  set(preset linux)
endif()
set(NATIVE_PRESET ${preset} CACHE STRING "configure preset of native/")
add_native_project(native_code SOURCE_DIR native PRESET ${NATIVE_PRESET})

add_executable(app main.cpp)
target_link_libraries(app PRIVATE gcpp::gcpp)
target_native_libraries(app PRIVATE native_code::geo)
