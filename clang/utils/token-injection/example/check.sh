#!/bin/sh
# Builds the example with the given clang++ and runs it: prints 12. gcpp is
# taken from GCPP_DIR, by default the source tree's. GCPP_GENERATOR picks the
# CMake generator (default Ninja; "Ninja Multi-Config" builds Release).
# GCPP_CMAKE_ARGS: more CMake options (a shape of check-matrix.sh); with
# GCPP_RUN=0 the program is built, not run (a cross build). GCPP_UPGRADE=<the
# compiler's VERSION file>: a package upgraded in place after the first build
# (a new revision in VERSION), and the build made again. GCPP_EDIT=1: the
# example is built from a copy whose native code is then edited (geo.cppm),
# built again, and then nothing more is to do.
set -e
CXX=${1:?usage: check.sh <clang++> [build dir]}
B=${2:-$(mktemp -d)}
HERE=$(cd "$(dirname "$0")" && pwd)
GCPP_DIR=${GCPP_DIR:-$HERE/../cmake/gcpp}
SRC=$HERE
if [ -n "${GCPP_EDIT:-}" ]; then
  SRC=$B/src
  rm -rf "$SRC" && mkdir -p "$SRC" && cp -r "$HERE"/. "$SRC"
fi
G=${GCPP_GENERATOR:-Ninja}
CMAKE=${GCPP_CMAKE:-cmake} # GCPP_CMAKE: another CMake
# shellcheck disable=SC2086 # GCPP_CMAKE_ARGS is a list of options
"$CMAKE" -G "$G" -DCMAKE_CXX_COMPILER="$CXX" -Dgcpp_DIR="$GCPP_DIR" ${GCPP_CMAKE_ARGS:-} \
  -S "$SRC" -B "$B" >/dev/null
# Fails when a build with nothing changed runs a compile, a scan or a link
# (the compiler stamp and the native step always run).
nothing_to_do() {
  if "$CMAKE" --build "$B" $C | grep -E "Building|Scanning|Linking"; then
    echo "check.sh: nothing changed, and the build ran the steps above" >&2
    exit 1
  fi
}
if [ "$G" = "Ninja Multi-Config" ]; then
  C="--config Release"
  APP="$B/Release/app"
else
  C=""
  APP="$B/app"
fi
"$CMAKE" --build "$B" $C > "$B/first.log" 2>&1 || { cat "$B/first.log"; exit 1; }
cat "$B/first.log"
# geo's module interfaces are compiled once, not again for app, which imports
# them (CMake 4.4 and later would for a target with other options, and names
# such a copy geo@synth_<n>).
if grep -q "geo@synth" "$B/first.log"; then
  echo "check.sh: geo's module interfaces were compiled again for app" >&2
  exit 1
fi
if [ -n "${GCPP_UPGRADE:-}" ]; then
  echo "upgraded $(date +%s)" > "$GCPP_UPGRADE"
  "$CMAKE" --build "$B" $C
  grep -q upgraded "$B/gcpp/compiler"
fi
# Again: the second build reads the dependencies the first one recorded. The
# plan step wrote the load files after CMake's module scans read them, so
# those scans may run again.
"$CMAKE" --build "$B" $C
nothing_to_do
if [ -n "${GCPP_EDIT:-}" ]; then
  # A body of native code changes, not what it exports: built once, then
  # nothing is left to do, in the native step either.
  echo "// edited" >> "$SRC/geo.cppm"
  "$CMAKE" --build "$B" $C
  nothing_to_do
  "${CMAKE_MAKE_PROGRAM:-ninja}" -f "$B/gcpp/native.ninja" -n | grep -q "no work to do"
fi
if [ "${GCPP_RUN:-1}" != 0 ]; then
  test "$("$APP")" = 12
fi
# The compiles CMake runs and the plan's commands run with the same
# runtime-path (4.6).
test "$(grep -ho "path_list_prepend:[^ ]*" "$B"/build*.ninja | sort -u)" = \
     "$(grep -rho "path_list_prepend:[^ ]*" "$B"/gcpp --include=native.ninja | sort -u)"
echo ok
