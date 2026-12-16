# gcpp-toolchain.cmake: a CMake toolchain file that makes this package's compilers the project's, so that
# the whole setup of a gcpp project is
#
#   cmake -G Ninja -S <src> -B <build> -DCMAKE_TOOLCHAIN_FILE=<package>/lib/cmake/gcpp/gcpp-toolchain.cmake
#
# It sets CMAKE_C_COMPILER, CMAKE_CXX_COMPILER and clang-scan-deps to the package's bin/ (found from this
# file's own location, so the package can be moved), and puts the package on CMAKE_PREFIX_PATH, so
# find_package(gcpp) needs nothing else. It chooses no target: a cross build or the MSVC ABI adds
# -DCMAKE_CXX_COMPILER_TARGET=... (x86_64-pc-windows-msvc) as usual. CMake reads this file before
# project() and again in every try_compile.
get_filename_component(_gcpp_root "${CMAKE_CURRENT_LIST_DIR}/../../.." ABSOLUTE)
if(CMAKE_HOST_WIN32)
  set(_gcpp_exe ".exe")
else()
  set(_gcpp_exe "")
endif()
set(CMAKE_C_COMPILER "${_gcpp_root}/bin/clang${_gcpp_exe}")
set(CMAKE_CXX_COMPILER "${_gcpp_root}/bin/clang++${_gcpp_exe}")
set(CMAKE_CXX_COMPILER_CLANG_SCAN_DEPS "${_gcpp_root}/bin/clang-scan-deps${_gcpp_exe}")
if(NOT _gcpp_root IN_LIST CMAKE_PREFIX_PATH)
  list(APPEND CMAKE_PREFIX_PATH "${_gcpp_root}")
endif()
unset(_gcpp_exe)
