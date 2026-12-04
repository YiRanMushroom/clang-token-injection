#!/bin/bash
# Build the example with a built clang and run its tests:
#   check.sh <bin-dir-of-clang> <scratch-dir> [<gcc-toolchain-dir>]
# A GCC toolchain directory gives the C++ standard library (as
# CLANG_TEST_GCC_TOOLCHAIN does for the lit tests); the program finds it at
# run time through an rpath.
set -euo pipefail
bin=$1
work=$2
src=$(cd "$(dirname "$0")" && pwd)
flags=()
if [ $# -ge 3 ]; then
  libdir=$3/lib64
  [ -d "$libdir" ] || libdir=$3/lib
  flags=("-DCMAKE_CXX_FLAGS=--gcc-toolchain=$3"
         "-DCMAKE_EXE_LINKER_FLAGS=-Wl,-rpath,$libdir")
fi
rm -rf "$work"
cmake -S "$src" -B "$work" -G Ninja -DCMAKE_CXX_COMPILER="$bin/clang++" \
  "${flags[@]}" >"$work.configure.log"
ninja -C "$work" >"$work.build.log"
ctest --test-dir "$work" --output-on-failure >"$work.ctest.log" ||
  { tail -n 40 "$work.ctest.log"; exit 1; }
echo PASS
