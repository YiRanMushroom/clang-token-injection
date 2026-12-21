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
#
# Before CMake 4.5, CMake's import std (CXX_MODULE_STD) compiles the standard library's modules once, in a
# target of its own (__cmake_cxx26), with no flags of the targets that import them, and a module file
# imported with other language options is refused. So with those versions this file makes gcpp's language
# options every target's (CMAKE_CXX_FLAGS, CMAKE_CXX_STANDARD 26, CMAKE_CXX_EXTENSIONS OFF: -std=c++26,
# not gnu++26). The options are added at the end of project() (this file is also CMAKE_PROJECT_INCLUDE),
# after CMake's checks of the compiler: for the MSVC ABI CMake finds the compiler's features by compiling
# with each older standard, where -freflection is an error.
# CMake 4.5 compiles them for each target that imports them, with its options; nothing is added.
#
# CMake finds the standard library's module manifest (for import std) by asking the compiler with none of
# the project's flags, so a library only those flags find (--gcc-toolchain=, --sysroot=) has none, and
# import std fails. When CMake's question finds nothing and the same question with the project's flags
# finds the manifest, this file sets CMAKE_CXX_STDLIB_MODULES_JSON to it.
#
# For the MSVC ABI, CMake 4.5 imports the MSVC STL's modules itself. Older CMake imports only libc++ or
# libstdc++ for Clang, and before 4.5 it tells which library a compile uses without the target: for the
# MSVC ABI it saw the compiler's own default library (the package's MinGW libc++) and compiled that
# library's std with the MSVC STL's headers. So with those versions this file puts the target into the
# flags CMake detects the library with (CMAKE_CXX_FLAGS_INIT): CMake sees the MSVC STL and says that its
# import std does not support it.
if(CMAKE_CXX_COMPILER_LOADED)
  # The end of project().
  get_property(_gcpp_try GLOBAL PROPERTY IN_TRY_COMPILE)
  if(NOT _gcpp_try AND NOT CMAKE_CXX_FLAGS MATCHES "-freflection")
    string(APPEND CMAKE_CXX_FLAGS " -std=c++26 -freflection -ftoken-injection -fdecorators")
  endif()
  unset(_gcpp_try)
  if(_gcpp_project_include)
    include("${_gcpp_project_include}")
  endif()
  return()
endif()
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

# The standard library's module manifest, as the compiler finds it with \p ARGN: empty if none.
function(_gcpp_stdlib_manifest out lib)
  execute_process(COMMAND "${CMAKE_CXX_COMPILER}" ${ARGN} -print-file-name=${lib}.modules.json
                  OUTPUT_VARIABLE _path OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
  if(NOT IS_ABSOLUTE "${_path}" OR NOT EXISTS "${_path}")
    set(_path "")
  endif()
  set(${out} "${_path}" PARENT_SCOPE)
endfunction()

# The manifest of the library the project's flags choose, when only those flags find it. For the MSVC
# ABI CMake finds the Microsoft library's itself.
get_property(_gcpp_try GLOBAL PROPERTY IN_TRY_COMPILE)
if(NOT _gcpp_try AND NOT DEFINED CMAKE_CXX_STDLIB_MODULES_JSON
   AND NOT CMAKE_CXX_COMPILER_TARGET MATCHES "msvc")
  # The project's flags: CMAKE_CXX_FLAGS, else the environment's CXXFLAGS (which CMake reads after this
  # file).
  if(DEFINED CMAKE_CXX_FLAGS)
    set(_gcpp_cxxflags "${CMAKE_CXX_FLAGS}")
  else()
    set(_gcpp_cxxflags "$ENV{CXXFLAGS}")
  endif()
  separate_arguments(_gcpp_flags NATIVE_COMMAND "${_gcpp_cxxflags}")
  if(CMAKE_CXX_COMPILER_TARGET)
    list(PREPEND _gcpp_flags "--target=${CMAKE_CXX_COMPILER_TARGET}")
  endif()
  if(CMAKE_SYSROOT)
    list(PREPEND _gcpp_flags "--sysroot=${CMAKE_SYSROOT}")
  endif()
  # The library: the flags' -stdlib=, else the driver's default for the host.
  if(_gcpp_cxxflags MATCHES "-stdlib=libc\\+\\+")
    set(_gcpp_lib libc++)
  elseif(_gcpp_cxxflags MATCHES "-stdlib=libstdc\\+\\+" OR NOT CMAKE_HOST_WIN32)
    set(_gcpp_lib libstdc++)
  else()
    set(_gcpp_lib libc++)
  endif()
  _gcpp_stdlib_manifest(_gcpp_plain ${_gcpp_lib})
  if(NOT _gcpp_plain)
    _gcpp_stdlib_manifest(_gcpp_json ${_gcpp_lib} ${_gcpp_flags})
    if(_gcpp_json)
      set(CMAKE_CXX_STDLIB_MODULES_JSON "${_gcpp_json}" CACHE FILEPATH
          "The standard library's module manifest, found with CMAKE_CXX_FLAGS")
    endif()
  endif()
  unset(_gcpp_cxxflags)
  unset(_gcpp_flags)
  unset(_gcpp_lib)
  unset(_gcpp_plain)
  unset(_gcpp_json)
endif()
unset(_gcpp_try)

if(CMAKE_VERSION VERSION_LESS 4.5)
  if(CMAKE_CXX_COMPILER_TARGET MATCHES "msvc" AND
     NOT CMAKE_CXX_FLAGS_INIT MATCHES "--target=")
    string(APPEND CMAKE_CXX_FLAGS_INIT " --target=${CMAKE_CXX_COMPILER_TARGET}")
  endif()
  # A project's own CMAKE_PROJECT_INCLUDE is still included, after the options.
  if(CMAKE_PROJECT_INCLUDE AND NOT CMAKE_PROJECT_INCLUDE STREQUAL CMAKE_CURRENT_LIST_FILE)
    set(_gcpp_project_include "${CMAKE_PROJECT_INCLUDE}")
  endif()
  set(CMAKE_PROJECT_INCLUDE "${CMAKE_CURRENT_LIST_FILE}")
  # Without extensions CMake names a standard in every compile, its own checks' too: C++26.
  set(CMAKE_CXX_STANDARD 26)
  set(CMAKE_CXX_EXTENSIONS OFF)
endif()
