#!/bin/sh
# Builds the example with the given clang++ and runs it: prints 12. gcpp is
# taken from GCPP_DIR, by default the source tree's. GCPP_GENERATOR picks the
# CMake generator (default Ninja; "Ninja Multi-Config" builds Release).
set -e
CXX=${1:?usage: check.sh <clang++> [build dir]}
B=${2:-$(mktemp -d)}
HERE=$(cd "$(dirname "$0")" && pwd)
GCPP_DIR=${GCPP_DIR:-$HERE/../cmake/gcpp}
G=${GCPP_GENERATOR:-Ninja}
cmake -G "$G" -DCMAKE_CXX_COMPILER="$CXX" -Dgcpp_DIR="$GCPP_DIR" -S "$HERE" -B "$B" >/dev/null
if [ "$G" = "Ninja Multi-Config" ]; then
  cmake --build "$B" --config Release
  APP="$B/Release/app"
else
  cmake --build "$B"
  APP="$B/app"
fi
test "$("$APP")" = 12
echo ok
