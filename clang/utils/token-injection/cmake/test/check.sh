#!/bin/bash
# Check target_native_macros with a built clang:
#   check.sh <bin-dir-of-clang> <scratch-dir>
# Configures this project with Ninja, builds it and runs app (the library
# runs at compile time: ABC), then changes the library only and checks that
# the library is relinked and app recompiled (ABC!).
set -euo pipefail
bin=$1
work=$2
src=$(cd "$(dirname "$0")" && pwd)
rm -rf "$work"
cmake -S "$src" -B "$work" -G Ninja -DCMAKE_C_COMPILER="$bin/clang" \
  -DCMAKE_CXX_COMPILER="$bin/clang++" >"$work.configure.log"
ninja -C "$work" >"$work.build1.log"
out=$("$work/app")
[ "$out" = ABC ] || { echo "FAIL: app printed '$out', expected ABC"; exit 1; }

cmake -S "$src" -B "$work" -DSUFFIX='!' >>"$work.configure.log"
ninja -C "$work" >"$work.build2.log"
grep -q 'main.cpp' "$work.build2.log" ||
  { echo "FAIL: app was not recompiled after the library changed"; exit 1; }
out=$("$work/app")
[ "$out" = 'ABC!' ] || { echo "FAIL: app printed '$out', expected ABC!"; exit 1; }

ninja -C "$work" >"$work.build3.log"
grep -q 'no work to do' "$work.build3.log" ||
  { echo "FAIL: a third build was not a no-op"; exit 1; }
echo "PASS"
