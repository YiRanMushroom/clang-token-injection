#!/bin/sh
# Builds the example with the given clang++ (found first on the PATH, as the
# native project's preset wants it) and runs it: prints 12. gcpp is taken from
# GCPP_DIR, by default the source tree's.
set -e
CXX=${1:?usage: check.sh <clang++> [build dir]}
B=${2:-$(mktemp -d)}
HERE=$(cd "$(dirname "$0")" && pwd)
GCPP_DIR=${GCPP_DIR:-$HERE/../cmake/gcpp}
PATH=$(cd "$(dirname "$CXX")" && pwd):$PATH
export PATH
cmake -G Ninja -DCMAKE_CXX_COMPILER="$CXX" -Dgcpp_DIR="$GCPP_DIR" -S "$HERE" -B "$B" >/dev/null
cmake --build "$B"
test "$("$B/app")" = 12
echo ok
