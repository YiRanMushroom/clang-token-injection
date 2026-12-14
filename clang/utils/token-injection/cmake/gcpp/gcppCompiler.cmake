# gcppCompiler.cmake: the gcpp CMake package's compiler stamp, for a compiler
# without a VERSION file beside its bin/ (a development tree; a package's is
# compared by gcppCompiler.bat or gcppCompiler.sh). Run on every build (the
# custom target gcpp-compiler):
#
#   cmake -DGCPP_CXX=<compiler> -DGCPP_STAMP=<build>/gcpp/compiler -P gcppCompiler.cmake
#
# It writes the compiler's version (the first line of --version, which names
# its source revision) to GCPP_STAMP, only when it changed. Every compile of a
# target that uses gcpp, the plan step and the native step depend on the
# stamp: after a package is installed over another, the build makes again
# what the old compiler made (module files, which the new compiler cannot
# read, and objects). A file's time does not tell: an installed package keeps
# the times of its archive.
cmake_minimum_required(VERSION 3.25)
execute_process(COMMAND "${GCPP_CXX}" --version
                OUTPUT_VARIABLE v RESULT_VARIABLE rc ERROR_QUIET)
if(NOT rc EQUAL 0)
  message(FATAL_ERROR "gcpp: '${GCPP_CXX} --version' failed")
endif()
string(REGEX MATCH "^[^\n]*" v "${v}")
set(old "")
if(EXISTS "${GCPP_STAMP}")
  file(READ "${GCPP_STAMP}" old)
endif()
if(NOT old STREQUAL "${v}\n")
  file(WRITE "${GCPP_STAMP}" "${v}\n")
endif()
