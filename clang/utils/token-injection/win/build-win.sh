#!/bin/bash
# Cross-build the token-injection Clang for Windows hosts (x86_64-w64-mingw32, UCRT) on Linux, in
# the style of llvm-mingw, and package it as one zip that runs on Windows with nothing else
# installed (clang, lld, the mingw-w64 UCRT headers and import libraries, compiler-rt builtins,
# libc++/libc++abi/libunwind, and Clang's own <meta>).
#
# Two ways to get the target toolchain and runtimes (RUNTIMES=...):
#   llvm-mingw (default)  the pinned llvm-mingw release (downloaded, sha256 checked): its clang
#                         cross-compiles our clang + lld, and its x86_64-w64-mingw32 sysroot
#                         (mingw-w64 UCRT, libc++) and compiler-rt go into the package.
#   self                  everything built here from source (the fallback; slower): the steps
#                         stage1/toolchain/mingw/builtins/runtimes below.
#
#   usage: build-win.sh [llvm-project-source]   (default: the tree this script is in)
#   env:   W=<work dir>   (default /opt/clang-ti/win)    J=<parallel jobs> (default: ninja's)
#          HOST_CLANG=<path to clang>   a Clang 21 or later to build with; stage 1 is skipped.
#                     The other tools (ld.lld, llvm-ar, llvm-rc, llvm-dlltool, ...) are taken from
#                     its directory, else from the PATH, else from the newest /usr/lib/llvm-*/bin.
#          HOST_CC/HOST_CXX   compiler for stage 1 (default clang/clang++ if found, else cc/c++)
#          LLVM_MINGW_TARBALL=<path>   local copy of the llvm-mingw release (else it is downloaded)
#          CCACHE=<path>   a compiler cache (ccache) for the steps whose compiler is the same from one build to the
#                     next: with RUNTIMES=llvm-mingw the Windows compiler (llvm-mingw's clang) and its native
#                     tablegens (NATIVE_CC); with RUNTIMES=self stage 1 (HOST_CC; the later steps use stage 1's
#                     own clang, new in each source tree). Precompiled headers are off then: ccache cannot cache
#                     a compile that uses one. A llvm-mingw unpacked anew each time needs
#                     CCACHE_COMPILERCHECK=content (ccache's default compares the compiler's mtime).
#          NATIVE_CC/NATIVE_CXX   compiler for the native tablegens of the cross build
#                     (RUNTIMES=llvm-mingw; default HOST_CC/HOST_CXX)
#          RUNTIMES=self only:
#          MINGW_TARBALL=<path>   local copy of mingw-w64-v14.0.0.tar.bz2 (else it is downloaded)
#
# Steps (each logs to $W/logs/<step>.log):
#   llvm-mingw  RUNTIMES=llvm-mingw: fetch and unpack the release into $W.
#   stage1    only without HOST_CLANG: native clang + lld + binutils replacements from the same
#             source, installed into $W/stage1 (trunk libc++ needs Clang 21 or later).
#   toolchain $W/toolchain: wrappers $T-clang/$T-clang++ that run the host clang for the target
#             with the sysroot, the resource directory and the defaults of llvm-mingw; links to
#             the binutils replacements.
#   mingw     mingw-w64 headers and CRT (UCRT default), built with the stage-1 clang, into the
#             sysroot $W/toolchain/x86_64-w64-mingw32 (where clang looks for it by default).
#   builtins  compiler-rt builtins for x86_64-w64-mingw32 into $W/toolchain/lib/clang/<v>.
#   runtimes  libunwind, libc++abi, libc++ (shared and static, win32 threads) into the sysroot.
#             libc++ is the standard library of the package; <meta> ships with Clang itself
#             (lib/clang/<v>/include/cxx) and works on top of any standard library.
#   win       LLVM + clang + lld cross-compiled for the Windows host.
#   package   installed into the package prefix, the sysroot and the builtins copied next to it;
#             $W/gcpp-clang-win64-ucrt.zip (top directory gcpp-clang-win64-ucrt; VERSION says
#             which commit)
# Reruns are incremental: the CMake builds reuse their build directories; mingw-w64 is built once.
set -euo pipefail

HERE=$(cd "$(dirname "$0")" && pwd)
SRC=$(readlink -f "${1:-$HERE/../../../..}")
W=$(readlink -m "${W:-/opt/clang-ti/win}")
J=${J:-}                      # empty: ninja picks the job count
JOBS=(); [ -n "$J" ] && JOBS=(-j"$J")
T=x86_64-w64-mingw32
RUNTIMES=${RUNTIMES:-llvm-mingw}
LLVM_MINGW=llvm-mingw-20261202-ucrt-ubuntu-22.04-x86_64
LLVM_MINGW_SHA256=a6e2251b0e80035795726afe6b8f5be7c095826ff28434188ce18c4b82f0802b
LLVM_MINGW_URL=https://github.com/mstorsjo/llvm-mingw/releases/download/20261202/$LLVM_MINGW.tar.xz
MINGW=mingw-w64-v14.0.0
MINGW_SHA256=6eaf921d9eb987d3820b364ea9775bc19b965ec81490b6fdd716526c28e1995c
MINGW_URL=https://sourceforge.net/projects/mingw-w64/files/mingw-w64/mingw-w64-release/$MINGW.tar.bz2/download

[ -f "$SRC/llvm/CMakeLists.txt" ] || { echo "not an llvm-project tree: $SRC"; exit 1; }
DIRS="clang clang-tools-extra lld"; [ "$RUNTIMES" = self ] && DIRS="$DIRS compiler-rt libcxx libcxxabi libunwind runtimes"
for d in $DIRS; do
  [ -d "$SRC/$d" ] || { echo "missing $SRC/$d (sparse checkout? add it)"; exit 1; }
done
TOOLS="cmake ninja python3 zip"; [ "$RUNTIMES" = self ] && TOOLS="$TOOLS make"
for p in $TOOLS; do
  command -v $p > /dev/null || { echo "missing prerequisite: $p"; exit 1; }
done
if [ -z "${HOST_CC:-}" ]; then
  if command -v clang > /dev/null; then HOST_CC=clang HOST_CXX=clang++; else HOST_CC=cc HOST_CXX=c++; fi
fi

SHA=$(git -C "$SRC" rev-parse --short=12 HEAD)
S=$W/src B=$W/build L=$W/logs
TC=$W/toolchain              # target toolchain: wrappers, tool links, sysroot, resource dir
SYSROOT=$TC/$T               # mingw-w64 + libc++ for the target
PFX=gcpp-clang-win64-ucrt
P=$W/$PFX                    # final package prefix (recreated on every run)
ZIP=$W/$PFX.zip
mkdir -p "$S" "$B" "$L" "$TC"
T0=$(date +%s)

say() { echo "[$(( $(date +%s) - T0 ))s] $*"; }
run() {
  say "$1"
  if ! ( set -euo pipefail; "$2" ) > "$L/$1.log" 2>&1; then
    tail -40 "$L/$1.log"; echo "FAILED: $1 (see $L/$1.log)"; exit 1
  fi
}

# Common CMake settings for everything compiled for the target with the stage-1 toolchain.
target_cmake() {
  echo -DCMAKE_SYSTEM_NAME=Windows -DCMAKE_SYSTEM_PROCESSOR=x86_64 \
    -DCMAKE_C_COMPILER=$TC/bin/$T-clang -DCMAKE_CXX_COMPILER=$TC/bin/$T-clang++ \
    -DCMAKE_ASM_COMPILER=$TC/bin/$T-clang -DCMAKE_RC_COMPILER=$TC/bin/$T-windres \
    -DCMAKE_C_COMPILER_TARGET=$T -DCMAKE_CXX_COMPILER_TARGET=$T -DCMAKE_ASM_COMPILER_TARGET=$T \
    -DCMAKE_AR=$TC/bin/llvm-ar -DCMAKE_RANLIB=$TC/bin/llvm-ranlib \
    -DCMAKE_FIND_ROOT_PATH=$SYSROOT -DCMAKE_FIND_ROOT_PATH_MODE_PROGRAM=NEVER \
    -DCMAKE_FIND_ROOT_PATH_MODE_INCLUDE=ONLY -DCMAKE_FIND_ROOT_PATH_MODE_LIBRARY=ONLY \
    -DCMAKE_FIND_ROOT_PATH_MODE_PACKAGE=ONLY
}

# ------------------------------------------------------------------ llvm-mingw release
fetch_llvm_mingw() {
  cd $S
  if [ ! -s $LLVM_MINGW.tar.xz ]; then
    if [ -n "${LLVM_MINGW_TARBALL:-}" ]; then cp "$LLVM_MINGW_TARBALL" $LLVM_MINGW.tar.xz
    else curl -fL --retry 3 -o $LLVM_MINGW.tar.xz.part "$LLVM_MINGW_URL"
         mv $LLVM_MINGW.tar.xz.part $LLVM_MINGW.tar.xz; fi
  fi
  echo "$LLVM_MINGW_SHA256  $LLVM_MINGW.tar.xz" | sha256sum -c
  [ -x $W/$LLVM_MINGW/bin/$T-clang ] || tar -C $W -xf $LLVM_MINGW.tar.xz
  $W/$LLVM_MINGW/bin/$T-clang --version
}

# ------------------------------------------------------------------ stage 1: native toolchain
S1=$W/stage1
stage1() {
  local LINKER=()
  command -v ld.lld > /dev/null && LINKER=(-DLLVM_USE_LINKER=lld)
  cmake -G Ninja -S "$SRC/llvm" -B $B/stage1 \
    -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=$S1 \
    -DCMAKE_C_COMPILER=$HOST_CC -DCMAKE_CXX_COMPILER=$HOST_CXX "${LINKER[@]}" \
    ${CCACHE:+-DCMAKE_C_COMPILER_LAUNCHER=$CCACHE -DCMAKE_CXX_COMPILER_LAUNCHER=$CCACHE -DCMAKE_DISABLE_PRECOMPILE_HEADERS=ON} \
    -DLLVM_ENABLE_PROJECTS="clang;lld" -DLLVM_TARGETS_TO_BUILD=X86 \
    -DLLVM_ENABLE_ASSERTIONS=OFF -DLLVM_INCLUDE_TESTS=OFF -DLLVM_INCLUDE_BENCHMARKS=OFF \
    -DLLVM_INCLUDE_EXAMPLES=OFF -DLLVM_INCLUDE_DOCS=OFF -DCLANG_INCLUDE_TESTS=OFF \
    -DLLVM_ENABLE_ZSTD=OFF -DLLVM_ENABLE_LIBXML2=OFF -DLLVM_ENABLE_BINDINGS=OFF \
    -DCLANG_ENABLE_CIR=OFF -DCLANG_ENABLE_STATIC_ANALYZER=OFF -DCLANG_ENABLE_OBJC_REWRITER=OFF \
    -DLLVM_DISTRIBUTION_COMPONENTS="clang;clang-native-helper;clang-resource-headers;lld;llvm-ar;llvm-rc;llvm-dlltool;llvm-objcopy;llvm-nm" \
    -DLLVM_PARALLEL_LINK_JOBS=2
  ninja -C $B/stage1 "${JOBS[@]}" install-distribution llvm-tblgen clang-tblgen llvm-min-tblgen
  cd $S1/bin
  ln -sf llvm-ar llvm-ranlib; ln -sf llvm-rc llvm-windres; ln -sf llvm-objcopy llvm-strip
}

# ------------------------------------------------------------------ target toolchain wrappers
findtool() {  # host tool $1: next to HOST_CLANG, else on the PATH, else the newest LLVM package
  local d; d=$(dirname "$HOST_CLANG")
  if [ -x "$d/$1" ]; then echo "$d/$1"; return; fi
  if command -v "$1" > /dev/null; then command -v "$1"; return; fi
  ls /usr/lib/llvm-*/bin/"$1" 2> /dev/null | sort -V | tail -1 | grep . ||
    { echo "missing host tool: $1 (install lld/llvm, or use a HOST_CLANG directory that has it)" >&2; exit 1; }
}
toolchain() {
  mkdir -p $TC/bin $RES
  "$HOST_CLANG" --version
  cp -a "$("$HOST_CLANG" -print-resource-dir)/include" $RES/     # Clang's own headers, <meta>
  for t in ld.lld llvm-ar llvm-ranlib llvm-rc llvm-dlltool llvm-objcopy llvm-strip llvm-nm; do
    ln -sf "$(findtool $t)" $TC/bin/$t
  done
  ln -sf llvm-rc $TC/bin/llvm-windres     # llvm-rc acts as windres under that name
  for t in ar ranlib dlltool windres nm strip objcopy; do ln -sf llvm-$t $TC/bin/$T-$t; done
  ln -sf ld.lld $TC/bin/$T-ld
  # The defaults of llvm-mingw's wrappers; -Qunused-arguments keeps link-only flags quiet in
  # compile-only invocations (configure checks run with -Werror).
  local mode
  for mode in clang clang++; do
    local extra=""; [ $mode = clang++ ] && extra="--driver-mode=g++ -stdlib=libc++"
    cat > $TC/bin/$T-$mode <<EOF2
#!/bin/sh
exec "$HOST_CLANG" --target=$T --sysroot="$SYSROOT" -resource-dir="$RES" \
  -rtlib=compiler-rt -unwindlib=libunwind -fuse-ld=lld --ld-path="$TC/bin/ld.lld" \
  -Qunused-arguments $extra "\$@"
EOF2
    chmod +x $TC/bin/$T-$mode
  done
}

# ------------------------------------------------------------------ mingw-w64 (UCRT)
mingw() {
  cd $S
  if [ ! -s $MINGW.tar.bz2 ]; then
    if [ -n "${MINGW_TARBALL:-}" ]; then cp "$MINGW_TARBALL" $MINGW.tar.bz2
    else curl -fL --retry 3 -o $MINGW.tar.bz2.part "$MINGW_URL"; mv $MINGW.tar.bz2.part $MINGW.tar.bz2; fi
  fi
  echo "$MINGW_SHA256  $MINGW.tar.bz2" | sha256sum -c
  rm -rf $S/$MINGW; tar xf $MINGW.tar.bz2
  export PATH=$TC/bin:$PATH
  rm -rf $B/mingw-headers $B/mingw-crt; mkdir -p $B/mingw-headers $B/mingw-crt
  cd $B/mingw-headers
  $S/$MINGW/mingw-w64-headers/configure --host=$T --prefix=$SYSROOT --with-default-msvcrt=ucrt
  make install
  cd $B/mingw-crt
  $S/$MINGW/mingw-w64-crt/configure --host=$T --prefix=$SYSROOT --with-default-msvcrt=ucrt \
    --disable-lib32 --enable-lib64 CC=$T-clang AR=llvm-ar RANLIB=llvm-ranlib DLLTOOL=llvm-dlltool
  make -j"${J:-$(nproc)}"; make install
  touch $B/mingw.stamp
}

# ------------------------------------------------------------------ compiler-rt builtins
builtins() {
  cmake -G Ninja -S "$SRC/compiler-rt/lib/builtins" -B $B/builtins $(target_cmake) \
    -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=$RES \
    -DCMAKE_C_COMPILER_WORKS=1 -DCMAKE_CXX_COMPILER_WORKS=1 -DCMAKE_ASM_COMPILER_WORKS=1 \
    -DLLVM_CONFIG_PATH="" -DCOMPILER_RT_DEFAULT_TARGET_ONLY=TRUE \
    -DCOMPILER_RT_USE_BUILTINS_LIBRARY=TRUE -DLLVM_ENABLE_PER_TARGET_RUNTIME_DIR=OFF
  ninja -C $B/builtins "${JOBS[@]}" install
  local LIB; LIB=$($TC/bin/$T-clang -print-libgcc-file-name)
  [ -f "$LIB" ] || { echo "clang does not find the builtins it expects at $LIB"; exit 1; }
}

# ------------------------------------------------------------------ libunwind, libc++abi, libc++
runtimes() {
  cmake -G Ninja -S "$SRC/runtimes" -B $B/runtimes $(target_cmake) \
    -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=$SYSROOT \
    -DCMAKE_C_COMPILER_WORKS=1 -DCMAKE_CXX_COMPILER_WORKS=1 \
    -DLLVM_ENABLE_RUNTIMES="libunwind;libcxxabi;libcxx" \
    -DLIBUNWIND_USE_COMPILER_RT=ON -DLIBUNWIND_ENABLE_SHARED=ON -DLIBUNWIND_ENABLE_STATIC=ON \
    -DLIBCXXABI_USE_COMPILER_RT=ON -DLIBCXXABI_USE_LLVM_UNWINDER=ON \
    -DLIBCXXABI_ENABLE_SHARED=OFF -DLIBCXXABI_LIBDIR_SUFFIX="" \
    -DLIBCXX_USE_COMPILER_RT=ON -DLIBCXX_CXX_ABI=libcxxabi \
    -DLIBCXX_ENABLE_SHARED=ON -DLIBCXX_ENABLE_STATIC=ON -DLIBCXX_ENABLE_STATIC_ABI_LIBRARY=ON \
    -DLIBCXX_ENABLE_ABI_LINKER_SCRIPT=OFF -DLIBCXX_LIBDIR_SUFFIX="" \
    -DLIBCXX_INCLUDE_TESTS=OFF -DLIBCXX_INCLUDE_BENCHMARKS=OFF \
    -DLIBCXXABI_INCLUDE_TESTS=OFF -DLIBUNWIND_INCLUDE_TESTS=OFF
  ninja -C $B/runtimes "${JOBS[@]}" install
}

# ------------------------------------------------------------------ the Windows-hosted compiler
win() {
  # Tablegens: stage 1's when it was built, else LLVM builds native ones from this source
  # (build/win-*/NATIVE) with NATIVE_CC/NATIVE_CXX.
  local NATIVE CC_L=()
  # ccache: only for llvm-mingw's clang, which is the same in every build (stage 1's is new each time)
  local L=; [ -n "${CCACHE:-}" ] && [ "$RUNTIMES" = llvm-mingw ] && L=1 &&
    CC_L=(-DCMAKE_C_COMPILER_LAUNCHER=$CCACHE -DCMAKE_CXX_COMPILER_LAUNCHER=$CCACHE -DCMAKE_DISABLE_PRECOMPILE_HEADERS=ON)
  if [ -n "$BUILT_STAGE1" ]; then NATIVE=(-DLLVM_NATIVE_TOOL_DIR=$B/stage1/bin)
  else NATIVE=("-DCROSS_TOOLCHAIN_FLAGS_NATIVE=-DCMAKE_C_COMPILER=$NATIVE_CC;-DCMAKE_CXX_COMPILER=$NATIVE_CXX${L:+;-DCMAKE_C_COMPILER_LAUNCHER=$CCACHE;-DCMAKE_CXX_COMPILER_LAUNCHER=$CCACHE;-DCMAKE_DISABLE_PRECOMPILE_HEADERS=ON}")
  fi
  # Options mirror the Linux development configuration where they change behaviour
  # (assertions, the constant interpreter).
  cmake -G Ninja -S "$SRC/llvm" -B $WB $(target_cmake) \
    -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=$P \
    -DCMAKE_EXE_LINKER_FLAGS=-s -DCMAKE_SHARED_LINKER_FLAGS=-s \
    -DLLVM_HOST_TRIPLE=$T -DLLVM_DEFAULT_TARGET_TRIPLE=$T \
    "${NATIVE[@]}" "${CC_L[@]}" \
    -DLLVM_ENABLE_PROJECTS="clang;clang-tools-extra;lld" -DLLVM_TARGETS_TO_BUILD="X86;WebAssembly" \
    -DLLVM_ENABLE_ASSERTIONS=ON -DCLANG_USE_EXPERIMENTAL_CONST_INTERP=ON \
    -DCLANG_DEFAULT_RTLIB=compiler-rt -DCLANG_DEFAULT_UNWINDLIB=libunwind \
    -DCLANG_DEFAULT_CXX_STDLIB=libc++ -DCLANG_DEFAULT_LINKER=lld \
    -DLLVM_INCLUDE_TESTS=OFF -DLLVM_INCLUDE_BENCHMARKS=OFF -DLLVM_INCLUDE_EXAMPLES=OFF \
    -DLLVM_INCLUDE_DOCS=OFF -DLLVM_INCLUDE_UTILS=OFF -DCLANG_INCLUDE_TESTS=OFF \
    -DLLVM_ENABLE_ZLIB=OFF -DLLVM_ENABLE_ZSTD=OFF -DLLVM_ENABLE_LIBXML2=OFF \
    -DLLVM_ENABLE_LIBEDIT=OFF -DLLVM_ENABLE_BINDINGS=OFF \
    -DCLANGD_ENABLE_REMOTE=OFF -DCLANGD_BUILD_XPC=OFF \
    -DCLANG_ENABLE_CIR=OFF -DCLANG_ENABLE_STATIC_ANALYZER=OFF -DCLANG_ENABLE_OBJC_REWRITER=OFF \
    -DLLVM_DISTRIBUTION_COMPONENTS="clang;clangd;clang-format;clang-scan-deps;clang-native-helper;clang-resource-headers;gcpp-package;libclang;libclang-headers;lld;llvm-ar;llvm-ranlib;llvm-rc;llvm-dlltool;llvm-objcopy;llvm-strip;llvm-nm;llvm-dwarfdump" \
    -DLLVM_PARALLEL_LINK_JOBS=2
  ninja -C $WB "${JOBS[@]}" distribution
}

package() {
  rm -rf $P
  ninja -C $WB install-distribution
  # Links of other drivers become copies in a zip: keep clang, clang++ and ld.lld (what the
  # mingw driver runs; a link to lld.exe), clang-cl and lld-link for the MSVC target
  # (x86_64-pc-windows-msvc, with an installed Visual Studio), and wasm-ld, which emscripten runs
  # by that name (the WebAssembly target, with llvm-ar, llvm-ranlib, llvm-nm, llvm-objcopy,
  # llvm-strip and llvm-dwarfdump); the others would only add copies of the binaries.
  (cd $P/bin && rm -f clang-cpp.exe clang-dxc.exe ld64.lld.exe)
  # The MSVC target links with the platform's runtime (the package has no compiler-rt for
  # it): config files that clang and clang++ (--target=x86_64-pc-windows-msvc) and clang-cl
  # read.
  echo "--rtlib=platform" > $P/bin/x86_64-pc-windows-msvc.cfg
  echo "/clang:--rtlib=platform" > $P/bin/clang-cl.cfg
  cp -aL $SYSROOT $P/$T                                 # headers, import libs, libc++
  # The std module sources that $T/lib/libc++.modules.json names (../../share/libc++/v1):
  # `import std;` (CMake's CMAKE_CXX_MODULE_STD). Built by RUNTIMES=self, they are in the
  # sysroot already.
  if [ -d "$(dirname $SYSROOT)/share/libc++/v1" ]; then
    mkdir -p $P/share; rm -rf $P/share/libc++; cp -aL "$(dirname $SYSROOT)/share/libc++" $P/share/
  fi
  local PV; PV=$(ls $P/lib/clang)                       # the packaged clang's version
  mkdir -p $P/lib/clang/$PV/lib/windows                 # compiler-rt (builtins, ...)
  cp -a $RTLIB/windows/*x86_64* $P/lib/clang/$PV/lib/windows/
  cp $SYSROOT/bin/libc++.dll $SYSROOT/bin/libunwind.dll $P/bin/   # for clang.exe itself
  echo "$SHA $(git -C "$SRC" log -1 --format=%cI)" > $P/VERSION
  rm -f $ZIP
  # A zip entry's time is a local time with no zone, and Windows' unzip (Expand-Archive, Explorer) reads it as the
  # user's local time: zipped in UTC (CI) and unpacked at UTC-7, the files were 7 hours in the future, and CMake's
  # build.ninja then regenerated forever ("still dirty after 100 tries", t234 on D:). Zipped at UTC-12, no zone on
  # earth reads a time later than the real one.
  cd $W && TZ=Etc/GMT+12 zip -qr $ZIP $PFX              # symlinks are stored as copies
  ls -l $ZIP
}

BUILT_STAGE1=
WB=$B/win-$RUNTIMES           # build dir of the Windows-hosted compiler
if [ "$RUNTIMES" = llvm-mingw ]; then
  TC=$W/$LLVM_MINGW; SYSROOT=$TC/$T
  run llvm-mingw fetch_llvm_mingw
  RTLIB=$(echo $TC/lib/clang/*/lib)
  NATIVE_CC=${NATIVE_CC:-$HOST_CC} NATIVE_CXX=${NATIVE_CXX:-$HOST_CXX}
elif [ "$RUNTIMES" = self ]; then
  if [ -z "${HOST_CLANG:-}" ]; then run stage1 stage1; HOST_CLANG=$S1/bin/clang; BUILT_STAGE1=1; fi
  HOST_CLANG=$(readlink -f "$HOST_CLANG")
  V=$(basename "$("$HOST_CLANG" -print-resource-dir)")   # the host clang's resource version
  RES=$TC/lib/clang/$V          # resource directory used for the target (headers + builtins)
  run toolchain toolchain
  if [ -e $B/mingw.stamp ]; then say "mingw (cached)"; else run mingw mingw; fi
  run builtins builtins
  run runtimes runtimes
  RTLIB=$RES/lib
  NATIVE_CC=$HOST_CLANG NATIVE_CXX=$HOST_CLANG++
else
  echo "RUNTIMES must be llvm-mingw or self"; exit 1
fi
run win win
run package package
say "done: $ZIP"
