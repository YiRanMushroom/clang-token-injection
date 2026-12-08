# Generative C++ (gcpp): the CMake package. find_package(gcpp REQUIRED) provides
#
#   gcpp::gcpp                an INTERFACE target with the options of the
#                             language extensions; link it to every target
#                             that uses them
#   add_native_project(), target_native_libraries()   in the program's project
#                             (gcppNativeProject.cmake)
#   native_library()          in a native project (gcppNativeLibrary.cmake)
#
# It is found as <package>/lib/cmake/gcpp: with the package's bin directory on
# the PATH, CMAKE_PREFIX_PATH=<package> or gcpp_DIR=<package>/lib/cmake/gcpp.

include_guard(GLOBAL)

set(GCPP_COMPILE_OPTIONS -std=c++26 -freflection -ftoken-injection -fdecorators)
if(NOT TARGET gcpp::gcpp)
  add_library(gcpp::gcpp INTERFACE IMPORTED GLOBAL)
  set_target_properties(gcpp::gcpp PROPERTIES
    INTERFACE_COMPILE_OPTIONS "${GCPP_COMPILE_OPTIONS}")
endif()

include("${CMAKE_CURRENT_LIST_DIR}/gcppNativeProject.cmake")
include("${CMAKE_CURRENT_LIST_DIR}/gcppNativeLibrary.cmake")
