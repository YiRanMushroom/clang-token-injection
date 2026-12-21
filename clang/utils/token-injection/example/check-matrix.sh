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
# (mingw and x86_64-pc-windows-msvc): win/smoke-win.ps1. import-std: CMake's
# import std (CXX_MODULE_STD), in the program and in native code; it needs a
# standard library with a module manifest (else it is skipped), which
# GCPP_STD_ARGS and GCPP_STD_CXXFLAGS may name (for a GCC: GCPP_STD_CXXFLAGS=
# --gcc-toolchain=<gcc>, GCPP_STD_ARGS=
# "-DCMAKE_CXX_STDLIB_MODULES_JSON=<gcc>/lib64/libstdc++.modules.json
# -DCMAKE_EXE_LINKER_FLAGS=-Wl,-rpath,<gcc>/lib64"). import-std-toolchain: the
# same through the toolchain file of a package of CXX, with the CMake
# GCPP_OLD_CMAKE (skipped without it): one before 4.5, which compiles std once
# for all targets, and GCPP_OLD_CMAKE_ARGS (its
# -DCMAKE_EXPERIMENTAL_CXX_IMPORT_STD=<uuid> after 3.31);
# toolchain-msvc-configure: that CMake and toolchain file configure a project
# for x86_64-pc-windows-msvc (not built; the checks compile without linking, as
# this machine has no MSVC linker), and CMake tells the standard library with
# the target (not this machine's library). import-std-manifest: import std
# through the toolchain file with this CMake, GCPP_STD_CXXFLAGS and no
# CMAKE_CXX_STDLIB_MODULES_JSON: the file finds the manifest with the flags
# (skipped without GCPP_STD_CXXFLAGS). cross-import-std: the
# program only (the package's libc++); native code gets this machine's
# default library in a cross build. upgrade: the import-gtl shape built with a
# package, which is then upgraded in place (its VERSION changes) and built
# again (check.sh, GCPP_UPGRADE); edit-noop: native code edited after a
# build, then a no-op build (check.sh, GCPP_EDIT); cross-upgrade: in a cross build, where a
# module file of the program read by the native side fails. macro-mode:
# GCPP_EXPERIMENTAL_MACRO_SUPPORT=ON, the program importing std.all: every
# compile of gcpp code, std.all's and the native ones included, has
# -fexperimental-macro-support (a module file of the other mode is an error).
# print-generated: GCPP_PRINT_GENERATED=ON writes the view of each program
# unit (module units too) to gcpp/generated/<source>.gen.cpp, the .clangd
# beside them; the native compiles write none. emscripten-wrapper: the program
# compiled by a compiler driver that runs the package's clang with flags of
# its own, as Emscripten's em++ (EM_LLVM_ROOT=<package>/bin) and emscan-deps
# (adds them to clang-scan-deps' command line): an em++-shaped script
# (em++ --cflags) and toolchain file, without emsdk. The plan step runs the
# package's clang-scan-deps and the native compiles the package's clang++,
# with the wrapper's options as the program's own (4.5).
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
# import std: CMake does not tell the library in this cross build.
set(CMAKE_CXX_STANDARD_LIBRARY libc++)
set(CMAKE_CXX_STDLIB_MODULES_JSON "$P/x86_64-w64-mingw32/lib/libc++.modules.json")
# The package's runtime (its clang's defaults), for the links only.
set(CMAKE_EXE_LINKER_FLAGS_INIT "-fuse-ld=lld --rtlib=compiler-rt --unwindlib=libunwind -resource-dir=$P/lib/clang/$("$CXX" -dumpversion | cut -d. -f1)")
set(CMAKE_SHARED_LINKER_FLAGS_INIT "\${CMAKE_EXE_LINKER_FLAGS_INIT}")
set(CMAKE_AR "$(dirname "$CXX")/llvm-ar")
EOF
  CROSS="-DCMAKE_TOOLCHAIN_FILE=$W/mingw.cmake"
fi

failed=0
# run <name> <CMake options> <run it: 1 or 0> [compiler]; RUN_CXXFLAGS,
# RUN_CMAKE and RUN_GCPP_DIR are given to check.sh as CXXFLAGS, GCPP_CMAKE
# and GCPP_DIR.
run() {
  name=$1 args=$2 runs=$3 cxx=${4:-$CXX}
  rm -rf "$W/$name"
  if CXXFLAGS="${RUN_CXXFLAGS:-${CXXFLAGS:-}}" GCPP_CMAKE="${RUN_CMAKE:-cmake}" \
     GCPP_DIR="${RUN_GCPP_DIR:-$HERE/../cmake/gcpp}" \
     GCPP_RUN=$runs GCPP_CMAKE_ARGS="$args" sh "$HERE/check.sh" "$cxx" "$W/$name" \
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

if [ -n "${GCPP_STD_ARGS:-}" ] ||
   "$CXX" -print-file-name=libstdc++.modules.json | grep -q / ||
   "$CXX" -print-file-name=libc++.modules.json | grep -q /; then
  # shellcheck disable=SC2086 # a list of options
  RUN_CXXFLAGS="${GCPP_STD_CXXFLAGS:-}"
  run import-std "-DGCPP_EX_IMPORT_STD=ON ${GCPP_STD_ARGS:-}" 1
  RUN_CXXFLAGS=
else
  echo "SKIP import-std (the standard library has no module manifest; GCPP_STD_ARGS)"
fi
# A package of CXX: what is beside its bin directory, and a VERSION file.
mkdir -p "$W/pkg"
for e in "$(cd "$(dirname "$CXX")/.." && pwd)"/*; do
  [ "$(basename "$e")" = VERSION ] || ln -sfn "$e" "$W/pkg/$(basename "$e")"
done
upgrade() {
  name=$1 args=$2 runs=$3
  echo "before" > "$W/pkg/VERSION"
  rm -rf "$W/$name"
  if GCPP_UPGRADE="$W/pkg/VERSION" GCPP_RUN=$runs GCPP_CMAKE_ARGS="$args" \
       sh "$HERE/check.sh" "$W/pkg/bin/$(basename "$CXX")" "$W/$name" \
       > "$W/$name.log" 2>&1; then
    echo "PASS $name"
  else
    echo "FAIL $name (log: $W/$name.log)"
    failed=1
  fi
}
upgrade upgrade "-DGCPP_EX_IMPORT_GTL=ON" 1
# edit-noop: native code edited after a build, built again, then nothing is
# to do (an output a link leaves as it was must not rerun it forever).
rm -rf "$W/edit-noop"
if GCPP_EDIT=1 sh "$HERE/check.sh" "$CXX" "$W/edit-noop" > "$W/edit-noop.log" 2>&1; then
  echo "PASS edit-noop"
else
  echo "FAIL edit-noop (log: $W/edit-noop.log)"
  failed=1
fi
run macro-mode "-DGCPP_EXPERIMENTAL_MACRO_SUPPORT=ON -DGCPP_EX_IMPORT_STD_ALL=ON" 1
if [ -f "$W/macro-mode/gcpp/native.ninja" ] &&
   grep -q -- "-fexperimental-macro-support" "$W/macro-mode/build.ninja" &&
   ! grep "^  cmd = .* -c " "$W/macro-mode/gcpp/native.ninja" |
     grep -v -q -- "-fexperimental-macro-support" &&
   ! grep -q -- "-fexperimental-macro-support" "$W/default/build.ninja"; then
  echo "PASS macro-mode-options"
else
  echo "FAIL macro-mode-options (native.ninja and build.ninja of $W/macro-mode)"
  failed=1
fi
run print-generated "-DGCPP_PRINT_GENERATED=ON" 1
G="$W/print-generated/gcpp/generated"
if [ -f "$G/main.cpp.gen.cpp" ] && [ -f "$G/units.cppm.gen.cpp" ] &&
   grep -q "Generated view of" "$G/main.cpp.gen.cpp" &&
   grep -q "Suppress" "$G/.clangd" &&
   ! grep -q -- "-fprint-generated" "$W/print-generated/gcpp/native.ninja" &&
   [ ! -d "$W/default/gcpp/generated" ]; then
  echo "PASS print-generated-files"
else
  echo "FAIL print-generated-files ($G)"
  failed=1
fi
if [ -n "${GCPP_OLD_CMAKE:-}" ]; then
  # The package's CMake files, as a package has them.
  rm -f "$W/pkg/lib"
  mkdir -p "$W/pkg/lib/cmake"
  for e in "$(cd "$(dirname "$CXX")/../lib" && pwd)"/*; do
    [ "$(basename "$e")" = cmake ] || ln -sfn "$e" "$W/pkg/lib/$(basename "$e")"
  done
  rm -rf "$W/pkg/lib/cmake/gcpp"
  cp -r "$HERE/../cmake/gcpp" "$W/pkg/lib/cmake/gcpp"
  rm -f "$W/pkg/VERSION"
  RUN_CXXFLAGS="${GCPP_STD_CXXFLAGS:-}" RUN_CMAKE="$GCPP_OLD_CMAKE"
  RUN_GCPP_DIR="$W/pkg/lib/cmake/gcpp"
  # shellcheck disable=SC2086 # lists of options
  run import-std-toolchain "-DCMAKE_TOOLCHAIN_FILE=$W/pkg/lib/cmake/gcpp/gcpp-toolchain.cmake \
-DGCPP_EX_IMPORT_STD=ON ${GCPP_STD_ARGS:-} ${GCPP_OLD_CMAKE_ARGS:-}" 1 "$W/pkg/bin/$(basename "$CXX")"
  RUN_CXXFLAGS= RUN_CMAKE= RUN_GCPP_DIR=
  # toolchain-msvc-configure: the same CMake and toolchain file configure a
  # project for x86_64-pc-windows-msvc, where CMake finds the compiler's
  # features by compiling with each older standard (configured, not built; the
  # checks are not linked), and tells the standard library with the target:
  # not this machine's libstdc++.
  T="$W/toolchain-msvc-configure"
  rm -rf "$T" && mkdir -p "$T/src"
  printf 'cmake_minimum_required(VERSION 3.28)\nproject(p LANGUAGES CXX)\nmessage(STATUS "library: [${CMAKE_CXX_STANDARD_LIBRARY}]")\nadd_executable(app main.cpp)\n' > "$T/src/CMakeLists.txt"
  echo 'int main() {}' > "$T/src/main.cpp"
  if "$GCPP_OLD_CMAKE" -G Ninja -S "$T/src" -B "$T/b" -DCMAKE_CXX_COMPILER_TARGET=x86_64-pc-windows-msvc \
       -DCMAKE_TRY_COMPILE_TARGET_TYPE=STATIC_LIBRARY \
       -DCMAKE_TOOLCHAIN_FILE="$W/pkg/lib/cmake/gcpp/gcpp-toolchain.cmake" > "$T.log" 2>&1 &&
     grep -q "Detecting CXX compile features - done" "$T.log" &&
     ! grep -q "library: \[libstdc++\]" "$T.log" &&
     grep -q -- "-freflection" "$T/b/build.ninja"; then
    echo "PASS toolchain-msvc-configure"
  else
    echo "FAIL toolchain-msvc-configure (log: $T.log)"
    failed=1
  fi
else
  echo "SKIP import-std-toolchain (GCPP_OLD_CMAKE)"
  echo "SKIP toolchain-msvc-configure (GCPP_OLD_CMAKE)"
fi
# import-std-manifest: a package of CXX with its CMake files, its toolchain
# file and the flags that find the library, no manifest given.
if [ -n "${GCPP_STD_CXXFLAGS:-}" ]; then
  M="$W/pkg-manifest"
  rm -rf "$M" && mkdir -p "$M/lib/cmake"
  for e in "$(cd "$(dirname "$CXX")/.." && pwd)"/*; do
    case $(basename "$e") in lib|VERSION) ;; *) ln -sfn "$e" "$M/$(basename "$e")" ;; esac
  done
  for e in "$(cd "$(dirname "$CXX")/../lib" && pwd)"/*; do
    [ "$(basename "$e")" = cmake ] || ln -sfn "$e" "$M/lib/$(basename "$e")"
  done
  cp -r "$HERE/../cmake/gcpp" "$M/lib/cmake/gcpp"
  STD_NO_JSON=$(echo "${GCPP_STD_ARGS:-}" | sed 's/-DCMAKE_CXX_STDLIB_MODULES_JSON=[^ ]*//')
  RUN_CXXFLAGS="$GCPP_STD_CXXFLAGS" RUN_GCPP_DIR="$M/lib/cmake/gcpp"
  # shellcheck disable=SC2086 # a list of options
  run import-std-manifest "-DCMAKE_TOOLCHAIN_FILE=$M/lib/cmake/gcpp/gcpp-toolchain.cmake \
-DGCPP_EX_IMPORT_STD=ON $STD_NO_JSON" 1 "$M/bin/$(basename "$CXX")"
  RUN_CXXFLAGS= RUN_GCPP_DIR=
  if grep -q "^CMAKE_CXX_STDLIB_MODULES_JSON:FILEPATH=/" "$W/import-std-manifest/CMakeCache.txt" 2>/dev/null; then
    echo "PASS import-std-manifest-found"
  else
    echo "FAIL import-std-manifest-found ($W/import-std-manifest/CMakeCache.txt)"
    failed=1
  fi
else
  echo "SKIP import-std-manifest (GCPP_STD_CXXFLAGS)"
fi
# emscripten-wrapper: a package of CXX with its CMake files, an em++-shaped
# driver and emscan-deps, and a toolchain file as Emscripten's sets them.
E="$W/ems"
rm -rf "$E" && mkdir -p "$E/pkg/lib/cmake" "$E/bin"
for e in "$(cd "$(dirname "$CXX")/.." && pwd)"/*; do
  case $(basename "$e") in lib|VERSION) ;; *) ln -sfn "$e" "$E/pkg/$(basename "$e")" ;; esac
done
for e in "$(cd "$(dirname "$CXX")/../lib" && pwd)"/*; do
  [ "$(basename "$e")" = cmake ] || ln -sfn "$e" "$E/pkg/lib/$(basename "$e")"
done
cp -r "$HERE/../cmake/gcpp" "$E/pkg/lib/cmake/gcpp"
echo "--target=$("$CXX" -print-target-triple) -mllvm -disable-lsr -DGCPP_EX_WRAPPED=1" > "$E/bin/cflags"
cat > "$E/bin/em++" <<EOF
#!/bin/sh
[ "\$1" = --cflags ] && exec cat "$E/bin/cflags"
exec "$E/pkg/bin/clang++" \$(cat "$E/bin/cflags") "\$@"
EOF
cat > "$E/bin/emscan-deps" <<EOF
#!/bin/sh
exec "$E/pkg/bin/clang-scan-deps" "\$@" \$(cat "$E/bin/cflags")
EOF
chmod +x "$E/bin/em++" "$E/bin/emscan-deps"
cat > "$E/toolchain.cmake" <<EOF
set(CMAKE_CXX_COMPILER "$E/bin/em++")
set(CMAKE_CXX_COMPILER_CLANG_SCAN_DEPS "$E/bin/emscan-deps")
set(EMSCRIPTEN 1 CACHE INTERNAL "")
EOF
RUN_GCPP_DIR="$E/pkg/lib/cmake/gcpp"
run emscripten-wrapper "-DCMAKE_TOOLCHAIN_FILE=$E/toolchain.cmake -DGCPP_EX_IMPORT_GTL=ON" 1 "$E/bin/em++"
RUN_GCPP_DIR=
N="$W/emscripten-wrapper/gcpp/native.ninja"
if [ -f "$N" ] && grep -q -- "$E/pkg/bin/clang++" "$N" &&
   grep -q -- "-DGCPP_EX_WRAPPED=1" "$N" && ! grep -q -- "em++" "$N" &&
   grep -q "$E/pkg/bin/clang-scan-deps" "$W/emscripten-wrapper/build.ninja"; then
  echo "PASS emscripten-wrapper-native"
else
  echo "FAIL emscripten-wrapper-native ($N)"
  failed=1
fi
if [ -n "$CROSS" ]; then
  upgrade cross-upgrade "$CROSS -DGCPP_EX_IMPORT_GTL=ON" 0
  run cross-import-std "$CROSS -DGCPP_EX_IMPORT_STD=ON -DGCPP_EX_NATIVE_IMPORT_STD=OFF" 0
fi
exit $failed
