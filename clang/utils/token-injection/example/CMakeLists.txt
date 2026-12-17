# An example of native code (recon/spec/behavior.md 4.5): geo is a module with
# a target version and a native version. app calls geo::perimeter at compile
# time; the call runs geo's native version inside the compiler, which uses the
# ordinary shared library mathc, through the imported target mathc_api. units
# has both versions too; main.cpp and rec's native code import its target
# version. rec's native code imports geo and calls geo::perimeter in
# constant evaluation, which runs geo's native library. geohelp and tally
# are plain modules of geo; geo's native code imports geohelp, compiled for
# the native machine.
#
#   cmake -G Ninja -DCMAKE_CXX_COMPILER=<package>/bin/clang++ -S . -B build
#   cmake --build build && ./build/app
#
# gcpp is found with the package's bin directory on the PATH, or with
# -DCMAKE_PREFIX_PATH=<package>.
cmake_minimum_required(VERSION 3.28)
option(GCPP_EX_IMPORT_STD "CMake's import std (CXX_MODULE_STD): app imports std" OFF)
option(GCPP_EX_NATIVE_IMPORT_STD "with GCPP_EX_IMPORT_STD: geo's native code imports std" ON)
if(GCPP_EX_IMPORT_STD AND CMAKE_VERSION VERSION_LESS 4.0)
  set(CMAKE_EXPERIMENTAL_CXX_IMPORT_STD "0e5b6991-d74f-4b3d-a41c-cf096e0b2508") # 3.30, 3.31
endif()
project(native_example CXX)
if(GCPP_EX_IMPORT_STD)
  # CMake compiles std in a target of its own (__cmake_cxx26; CMake 4.5:
  # synthesized), for the program; the plan step compiles it for the
  # native machine.
  set(CMAKE_CXX_STANDARD 26)
  set(CMAKE_CXX_MODULE_STD ON)
endif()

# The project shapes of the path matrix (check-matrix.sh); the defaults are
# the example.
set(GCPP_EX_GEO STATIC CACHE STRING "geo: STATIC, SHARED or OBJECT")
set(GCPP_EX_MATHC SHARED CACHE STRING
    "mathc: SHARED, STATIC, IMPORTED (the library GCPP_EX_MATHC_FILE) or SHARED_IMPORTED")
set(GCPP_EX_MATHC_FILE "" CACHE FILEPATH
    "mathc built elsewhere (IMPORTED; SHARED_IMPORTED: the .so or .dll)")
set(GCPP_EX_MATHC_IMPLIB "" CACHE FILEPATH
    "SHARED_IMPORTED on Windows: mathc's import library, in another directory than the DLL")
option(GCPP_EX_IMPORT_GTL "geo imports gtl.native, and the program gtl.tokens" OFF)
option(GCPP_EX_IMPORT_STD_ALL "the program imports std.all (gcpp::std_all)" OFF)

# Ordinary C++, used by the native code. Made before find_package(gcpp):
# the package lists it all the same.
if(GCPP_EX_MATHC STREQUAL "IMPORTED")
  add_library(mathc UNKNOWN IMPORTED)
  set_target_properties(mathc PROPERTIES IMPORTED_LOCATION "${GCPP_EX_MATHC_FILE}")
elseif(GCPP_EX_MATHC STREQUAL "SHARED_IMPORTED")
  # As a package's config file gives a shared library: the runtime file
  # (IMPORTED_LOCATION) and, on Windows, the import library (IMPORTED_IMPLIB),
  # which need not be in the same directory (4.6).
  add_library(mathc SHARED IMPORTED)
  set_target_properties(mathc PROPERTIES IMPORTED_LOCATION "${GCPP_EX_MATHC_FILE}")
  if(GCPP_EX_MATHC_IMPLIB)
    set_target_properties(mathc PROPERTIES IMPORTED_IMPLIB "${GCPP_EX_MATHC_IMPLIB}")
  elseif(WIN32)
    # A cross build for Windows from another system: mathc is for the native
    # machine (4.6) and has no import library, which CMake asks for of a
    # shared library on Windows; the file itself is the one to link.
    set_target_properties(mathc PROPERTIES IMPORTED_IMPLIB "${GCPP_EX_MATHC_FILE}")
  endif()
else()
  add_library(mathc ${GCPP_EX_MATHC} mathc/mathc.cpp)
  set_target_properties(mathc PROPERTIES WINDOWS_EXPORT_ALL_SYMBOLS ON
                                         POSITION_INDEPENDENT_CODE ON)
endif()

find_package(gcpp REQUIRED)

# mathc as a package would give it: an imported target with usage
# requirements (its header's directory, definitions, options, what it
# links), written the ways Qt6::Core's are: definitions that depend on a
# property of the target that uses them and give a list (Qt's UNICODE;
# _UNICODE from $<TARGET_PROPERTY:QT_NO_UNICODE_DEFINES>), options in a
# generator expression with ';' in it (Qt's -Zc:__cplusplus;-permissive-), a
# directory that a generator expression leaves out; on Linux also a system
# library by name (Qt6::Core links mpr). mathc.h checks what arrives.
find_package(Threads REQUIRED)
add_library(mathc_api INTERFACE IMPORTED)
set_target_properties(mathc_api PROPERTIES
  INTERFACE_INCLUDE_DIRECTORIES
    "${CMAKE_CURRENT_SOURCE_DIR}/mathc/include;$<$<BOOL:$<TARGET_PROPERTY:MATHC_NO_API>>:/nonexistent>"
  INTERFACE_COMPILE_DEFINITIONS
    "$<$<NOT:$<BOOL:$<TARGET_PROPERTY:MATHC_NO_API>>>:MATHC_API=1;MATHC_LIST=1>"
  INTERFACE_COMPILE_OPTIONS "$<$<COMPILE_LANGUAGE:CXX>:-DMATHC_OPT_A=1;-DMATHC_OPT_B=1>"
  INTERFACE_LINK_LIBRARIES "mathc;Threads::Threads")
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  set_property(TARGET mathc_api APPEND PROPERTY INTERFACE_LINK_LIBRARIES m)
endif()

# What the native builds of the targets linking it use.
add_library(native_cfg INTERFACE)
target_native_compile_definitions(native_cfg INTERFACE GEO_UNIT=1)
target_native_link_libraries(native_cfg INTERFACE mathc_api)

add_library(geo ${GCPP_EX_GEO})
set_target_properties(geo PROPERTIES WINDOWS_EXPORT_ALL_SYMBOLS ON)
target_sources(geo PUBLIC FILE_SET CXX_MODULES FILES geo.cppm tally.cppm geohelp.cppm)
target_sources(geo PRIVATE geo_impl.cpp)
# gcpp::gtl brings gcpp::gcpp: geo uses gcpp through it.
target_link_libraries(geo PUBLIC gcpp::gtl native_cfg)
if(GCPP_EX_IMPORT_GTL)
  target_compile_definitions(geo PRIVATE GEO_IMPORT_GTL)
endif()
if(GCPP_EX_IMPORT_STD AND GCPP_EX_NATIVE_IMPORT_STD)
  target_compile_definitions(geo PRIVATE GEO_IMPORT_STD)
endif()

add_executable(app main.cpp)
target_sources(app PRIVATE FILE_SET CXX_MODULES FILES units.cppm rec.cppm)
# An INTERFACE library may link gcpp::gcpp; its linkers use gcpp.
add_library(uses_gcpp INTERFACE)
target_link_libraries(uses_gcpp INTERFACE gcpp::gcpp)
target_link_libraries(app PRIVATE geo uses_gcpp)
if(GCPP_EX_IMPORT_STD)
  target_compile_definitions(app PRIVATE APP_IMPORT_STD)
endif()
if(GCPP_EX_IMPORT_STD_ALL)
  target_compile_definitions(app PRIVATE APP_IMPORT_STD_ALL)
  target_link_libraries(app PRIVATE gcpp::std_all)
endif()
if(GCPP_EX_IMPORT_GTL)
  target_compile_definitions(app PRIVATE APP_IMPORT_GTL)
  target_link_libraries(app PRIVATE gcpp::gtl) # CMake 3.31: not through geo
endif()
