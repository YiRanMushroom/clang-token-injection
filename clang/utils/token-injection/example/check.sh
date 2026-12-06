#!/bin/sh
# Builds the example with the given clang++ and runs it: prints 12.
set -e
CXX=${1:?usage: check.sh <clang++> [build dir]}
B=${2:-$(mktemp -d)}
cmake -G Ninja -DCMAKE_CXX_COMPILER="$CXX" -S "$(dirname "$0")" -B "$B" >/dev/null
cmake --build "$B"
test "$("$B/app")" = 12
echo ok
