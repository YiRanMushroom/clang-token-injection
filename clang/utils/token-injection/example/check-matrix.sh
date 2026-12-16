#!/bin/sh
# The path matrix of the build flow: the example's project shapes through each
# route the plan step and the gcpp CMake package take (a test of check.sh for
# each). Most build-flow bugs were in a route no test took.
#
#   check-matrix.sh <clang++> [work dir]
#
# Routes: geo (a target with native code) static, shared or an object library;
# mathc (ordinary C++ its native code links) shared, static or imported (built
# elsewhere: a file, or a SHARED IMPORTED target in a directory of its own); native code importing a module of an imported library
# (gcpp::gtl's gtl.tokens); and each again for a cross build when
# GCPP_MINGW_SYSROOT names the Windows package (the program for
# x86_64-w64-mingw32, native code for this machine: built, not run). Windows
# (mingw and x86_64-pc-windows-msvc): win/smoke-win.ps1.
set -e
CXX=${1:?usage: check-matrix.sh <clang++> [work dir]}
W=${2:-$(mktemp -d)}
HERE=$(cd "$(dirname "$0")" && pwd)
mkdir -p "$W"

# mathc built elsewhere, for this machine: imported by the native code, in a
# cross build too (4.6: imported libraries in native link requirements are
# built for the native machine).
"$CXX" -fPIC -shared "$HERE/mathc/mathc.cpp" -o "$W/libmathc.so"
mkdir -p "$W/mathc-lib"
"$CXX" -fPIC -shared "$HERE/mathc/mathc.cpp" -o "$W/mathc-lib/libmathc.so"

SHAPES="default:
geo-shared:-DGCPP_EX_GEO=SHARED
geo-object:-DGCPP_EX_GEO=OBJECT
mathc-static:-DGCPP_EX_MATHC=STATIC
mathc-imported:-DGCPP_EX_MATHC=IMPORTED -DGCPP_EX_MATHC_FILE=$W/libmathc.so
mathc-shared-imported:-DGCPP_EX_MATHC=SHARED_IMPORTED -DGCPP_EX_MATHC_FILE=$W/mathc-lib/libmathc.so
import-gtl:-DGCPP_EX_IMPORT_GTL=ON"

CROSS=""
if [ -n "${GCPP_MINGW_SYSROOT:-}" ]; then
  P=$GCPP_MINGW_SYSROOT
  cat > "$W/mingw.cmake" <<EOF
set(CMAKE_SYSTEM_NAME Windows)
set(CMAKE_CXX_COMPILER_TARGET x86_64-w64-mingw32)
set(CMAKE_SYSROOT "$P")
set(CMAKE_CXX_FLAGS_INIT "-stdlib=libc++")
# The package's runtime (its clang's defaults), for the links only.
set(CMAKE_EXE_LINKER_FLAGS_INIT "-fuse-ld=lld --rtlib=compiler-rt --unwindlib=libunwind -resource-dir=$P/lib/clang/$("$CXX" -dumpversion | cut -d. -f1)")
set(CMAKE_SHARED_LINKER_FLAGS_INIT "\${CMAKE_EXE_LINKER_FLAGS_INIT}")
set(CMAKE_AR "$(dirname "$CXX")/llvm-ar")
EOF
  CROSS="-DCMAKE_TOOLCHAIN_FILE=$W/mingw.cmake"
fi

failed=0
run() {
  name=$1 args=$2 runs=$3
  rm -rf "$W/$name"
  if GCPP_RUN=$runs GCPP_CMAKE_ARGS="$args" sh "$HERE/check.sh" "$CXX" "$W/$name" \
       > "$W/$name.log" 2>&1; then
    echo "PASS $name"
  else
    echo "FAIL $name (log: $W/$name.log)"
    failed=1
  fi
}
while IFS=: read -r name args; do
  run "$name" "$args" 1
  if [ -n "$CROSS" ]; then
    run "cross-$name" "$CROSS $args" 0
  fi
done <<EOF
$SHAPES
EOF
exit $failed
