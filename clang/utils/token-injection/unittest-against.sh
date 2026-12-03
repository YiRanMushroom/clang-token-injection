#!/usr/bin/env bash
#===- unittest-against.sh - Unit-test new code against a prebuilt tree ---===#
#
# Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
# See https://llvm.org/LICENSE.txt for license information.
# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#
#===----------------------------------------------------------------------===#
#
# Build and run a gtest unit test of new code against a prebuilt LLVM/Clang
# tree, without ninja and without rebuilding the tree (token injection port:
# the worktrees are source-only; see the worker brief).
#
# Usage, inside a source worktree:
#   unittest-against.sh [-b BUILD] [-o OUT] [-j N] [-x LIB]... [-c] TEST.cpp [SRC.cpp...] [-- GTEST-ARGS...]
#
# TEST.cpp and SRC.cpp are files of the worktree: the test, and the new or
# changed code it needs that the prebuilt libraries do not have yet. Each file
# is compiled with BUILD's own command for it from compile_commands.json, or,
# for a file BUILD does not know (a new file), with the command of a file in the
# same directory (else of a clang/unittests file), with every path into BUILD's
# source tree pointed at the worktree; generated headers (.inc) still come from
# BUILD, so a .td change of the worktree is not seen. The objects are linked
# with BUILD's libraries (shared: every library, --as-needed, with an rpath;
# static: every archive in one group) and with gtest (BUILD's llvm_gtest
# libraries, or, when BUILD never built them, gtest compiled once from BUILD's
# commands into a cache next to OUT), then the test runs.
#
# Code in SRC.cpp replaces the same code of the libraries for calls from the
# test's objects, not for calls made inside the libraries.
#
# Options:
#   -b BUILD  the prebuilt tree (default: $TI_VERIFY_BUILD, else
#             /opt/clang-ti/wt-infra/build)
#   -o OUT    output directory (default:
#             /opt/clang-ti/scratch/<worktree>/utest/<test name>)
#   -j N      parallel compiles (default 8)
#   -x LIB    also link library LIB (e.g. clangTooling) that BUILD configured
#             but never built (a tree built for 'ninja clang' lacks the
#             libraries only tests use): its files are compiled once from
#             BUILD's sources and commands into a cache next to OUT
#   -c        compile and link only; do not run the test
# Exit status: the test's; 1 when a compile or the link failed.
#
# Example (TokenSequence, landed in the prebuilt tree's libclangAST):
#   clang/utils/token-injection/unittest-against.sh -x clangTooling \
#     clang/unittests/AST/TokenSequenceTest.cpp clang/lib/AST/TokenSequence.cpp
#
#===----------------------------------------------------------------------===#

set -euo pipefail

usage() { sed -n '/^# Usage/,/^# Exit status/p' "$0" | sed 's/^# \{0,1\}//'; exit 2; }

BUILD=${TI_VERIFY_BUILD:-/opt/clang-ti/wt-infra/build}
OUT=
JOBS=8
RUN=1
XLIBS=()
while getopts "b:o:j:x:ch" opt; do
  case $opt in
    b) BUILD=$OPTARG ;;
    o) OUT=$OPTARG ;;
    j) JOBS=$OPTARG ;;
    x) XLIBS+=("$OPTARG") ;;
    c) RUN=0 ;;
    *) usage ;;
  esac
done
shift $((OPTIND - 1))
FILES=()
while [ $# -gt 0 ] && [ "$1" != "--" ]; do FILES+=("$1"); shift; done
[ $# -gt 0 ] && shift
GTEST_ARGS=("$@")
[ ${#FILES[@]} -gt 0 ] || usage

ROOT=$(git rev-parse --show-toplevel)
BUILD=$(cd "$BUILD" && pwd)
DB=$BUILD/compile_commands.json
[ -f "$DB" ] || { echo "unittest-against: no $DB"; exit 1; }
# BUILD's source tree: CMAKE_HOME_DIRECTORY is its llvm/ directory.
SRC=$(dirname "$(sed -n 's/^CMAKE_HOME_DIRECTORY:INTERNAL=//p' "$BUILD/CMakeCache.txt")")
TEST_NAME=$(basename "${FILES[0]}" .cpp)
UTEST=/opt/clang-ti/scratch/$(basename "$(dirname "$ROOT")")/utest
OUT=${OUT:-$UTEST/$TEST_NAME}
mkdir -p "$OUT/obj" "$OUT/cmd"

# compile_scripts SUBDIR NOREPLACE FILE... : writes one shell script per file
# into SUBDIR/cmd (compiling it into SUBDIR/obj) and prints their paths.
compile_scripts() {
  python3 - "$DB" "$SRC" "$ROOT" "$1" "$2" "${@:3}" <<'PYEOF'
import json, os, shlex, sys
db_path, src, root, outdir, noreplace, files = (sys.argv[1], sys.argv[2], sys.argv[3], sys.argv[4],
                                               sys.argv[5] == "1", sys.argv[6:])
db = json.load(open(db_path))
by_rel = {}
for e in db:
    f = os.path.normpath(os.path.join(e["directory"], e["file"]))
    if f.startswith(src + "/"):
        by_rel.setdefault(os.path.relpath(f, src), e)

# "@lib:NAME" stands for every file of library NAME.
expanded = []
for f in files:
    if not f.startswith("@lib:"):
        expanded.append(f); continue
    lib = f[len("@lib:"):]
    pats = (f"/obj.{lib}.dir/", f"/{lib}.dir/")
    def text(e):
        return e.get("output", "") + " " + e.get("command", " ".join(e.get("arguments", [])))
    sel = sorted(rel for rel, e in by_rel.items() if any(p in text(e) for p in pats))
    if not sel:
        sys.exit(f"unittest-against: library {lib} has no files in {db_path}")
    expanded += sel
files = expanded

def entry_for(rel):
    if rel in by_rel:
        return by_rel[rel]
    d = os.path.dirname(rel)
    for cand in sorted(by_rel):
        if os.path.dirname(cand) == d:
            return by_rel[cand]
    for cand in sorted(by_rel):
        if cand.startswith("clang/unittests/"):
            return by_rel[cand]
    sys.exit(f"unittest-against: no compile command for {rel} or a neighbour")

for f in files:
    base = src if noreplace else root
    absf = os.path.normpath(os.path.join(base, f) if not os.path.isabs(f) else f)
    rel = os.path.relpath(absf, base)
    e = entry_for(rel)
    args = shlex.split(e["command"]) if "command" in e else list(e["arguments"])
    # Drop a compiler launcher (ccache, env, ...).
    while args and not os.path.basename(args[0]).startswith(("clang", "g++", "gcc", "c++")):
        args.pop(0)
    entry_file = os.path.normpath(os.path.join(e["directory"], e["file"]))
    out, i = [], 0
    while i < len(args):
        a = args[i]
        if a in ("-o", "-MF", "-MT", "-MQ"): i += 2; continue
        if a in ("-c", "-MD", "-MMD", "-gsplit-dwarf"): i += 1; continue
        if not a.startswith("-") and os.path.normpath(os.path.join(e["directory"], a)) == entry_file:
            i += 1; continue
        out.append(a if noreplace else a.replace(src, root)); i += 1
    obj = os.path.join(outdir, "obj", rel.replace("/", "_") + ".o")
    log = os.path.join(outdir, "cmd", rel.replace("/", "_") + ".log")
    out += ["-c", absf, "-o", obj]
    script = os.path.join(outdir, "cmd", rel.replace("/", "_") + ".sh")
    with open(script, "w") as s:
        s.write(f"cd {shlex.quote(e['directory'])}\n")
        s.write(f"nice -n 5 {shlex.join(out)} > {shlex.quote(log)} 2>&1 || "
                f"{{ echo '== compile failed: {rel}'; cat {shlex.quote(log)}; exit 1; }}\n")
    print(script)
PYEOF
}

run_scripts() { [ $# -eq 0 ] || printf '%s\n' "$@" | xargs -P "$JOBS" -n 1 bash; }

# have_lib NAME: BUILD has built library NAME (shared or static).
have_lib() { [ -e "$BUILD/lib/lib$1.so" ] || [ -e "$BUILD/lib/lib$1.a" ]; }

# gtest: BUILD's libraries if it built them, else objects compiled once.
GTEST_LINK=()
if have_lib llvm_gtest && have_lib llvm_gtest_main; then
  GTEST_LINK=(-lllvm_gtest_main -lllvm_gtest)
else
  GCACHE=$UTEST/gtest-$(echo "$BUILD" | md5sum | cut -c1-8)
  mkdir -p "$GCACHE/obj" "$GCACHE/cmd"
  GSRC=(third-party/unittest/googletest/src/gtest-all.cc
        third-party/unittest/googlemock/src/gmock-all.cc
        third-party/unittest/UnitTestMain/TestMain.cpp)
  if [ ! -f "$GCACHE/done" ]; then
    echo "unittest-against: compiling gtest for $BUILD (once, into $GCACHE)"
    mapfile -t S < <(compile_scripts "$GCACHE" 1 "${GSRC[@]}")
    run_scripts "${S[@]}" || { echo "unittest-against: gtest failed to compile"; exit 1; }
    touch "$GCACHE/done"
  fi
  GTEST_LINK=("$GCACHE"/obj/*.o)
fi

# Libraries BUILD never built (-x), compiled once each.
XLINK=()
for LIB in "${XLIBS[@]}"; do
  XCACHE=$UTEST/lib-$(echo "$BUILD" | md5sum | cut -c1-8)/$LIB
  mkdir -p "$XCACHE/obj" "$XCACHE/cmd"
  if [ ! -f "$XCACHE/done" ]; then
    echo "unittest-against: compiling $LIB for $BUILD (once, into $XCACHE)"
    mapfile -t S < <(compile_scripts "$XCACHE" 1 "@lib:$LIB")
    [ ${#S[@]} -gt 0 ] || exit 1
    run_scripts "${S[@]}" || { echo "unittest-against: $LIB failed to compile"; exit 1; }
    rm -f "$XCACHE/lib$LIB.a"
    touch "$XCACHE/done"
  fi
  # An archive, so that only the members the test needs are linked (and not
  # their dependencies on other libraries BUILD never built).
  [ -f "$XCACHE/lib$LIB.a" ] || ar rcs "$XCACHE/lib$LIB.a" "$XCACHE"/obj/*.o
  XLINK+=("$XCACHE/lib$LIB.a")
done

# The files of the test.
rm -f "$OUT"/obj/*.o
mapfile -t S < <(compile_scripts "$OUT" 0 "${FILES[@]}")
[ ${#S[@]} -eq ${#FILES[@]} ] || exit 1
run_scripts "${S[@]}" || { echo "unittest-against: compile failed"; exit 1; }

# Link with the tree's libraries.
CXX=$(sed -n 's/^cd .*//; s/^nice -n 5 \([^ ]*\) .*/\1/p' "${S[0]}")
LIBS=()
if [ -e "$BUILD/lib/libLLVMSupport.so" ]; then
  LIBS=(-Wl,--as-needed "$BUILD"/lib/libclang*.so "$BUILD"/lib/libLLVM*.so -Wl,--no-as-needed
        -Wl,-rpath,"$BUILD/lib" -lpthread)
else
  read -r -a SYS <<< "$("$BUILD/bin/llvm-config" --system-libs 2>/dev/null || echo "-lz -lpthread -ldl -lrt -lm")"
  LIBS=(-Wl,--start-group "$BUILD"/lib/libclang*.a "$BUILD"/lib/libLLVM*.a -Wl,--end-group "${SYS[@]}")
fi
LD=()
command -v ld.lld >/dev/null && LD=(-fuse-ld=lld)
BIN=$OUT/$TEST_NAME
"$CXX" "${LD[@]}" "$OUT"/obj/*.o "${XLINK[@]}" "${GTEST_LINK[@]}" -L"$BUILD/lib" "${LIBS[@]}" -o "$BIN" \
  > "$OUT/link.log" 2>&1 || {
  echo "unittest-against: link failed"; cat "$OUT/link.log"
  if grep -q "undefined symbol" "$OUT/link.log"; then
    MISSING=$(grep -o 'obj[.]clang[A-Za-z]*[.]dir' "$DB" | sort -u | sed 's/^obj[.]//; s/[.]dir$//' |
              while read -r L; do have_lib "$L" || printf '%s ' "$L"; done)
    echo "unittest-against: a library BUILD never built? add -x LIB; BUILD lacks: ${MISSING:-none}"
  fi
  exit 1
}

[ $RUN -eq 1 ] || { echo "unittest-against: built $BIN"; exit 0; }
"$BIN" "${GTEST_ARGS[@]}"
