// recon/spec/behavior.md 4.6: the driver flags of the three compiles.
// -fmodule-version=native compiles the native version; -fnative-machine
// compiles for the native target with the native options; module files named
// by their logical names; -fnative-module-dir.

// RUN: rm -rf %t && mkdir -p %t/nm && touch %t/nm/b@native.pcm %t/nm/a@native.pcm %t/x.obj %t/x.cpp

// -fmodule-version.
// RUN: %clang -### -c -std=c++26 -fmodule-version=native %s -o %t/x.o 2>&1 \
// RUN:   | FileCheck %s --check-prefix=VERSION
// VERSION: "-cc1"
// VERSION-SAME: "-fgcpp-native-build"
// RUN: %clang -### -c -std=c++26 -fmodule-version=target %s -o %t/x.o 2>&1 \
// RUN:   | FileCheck %s --check-prefix=TARGET
// TARGET-NOT: "-fgcpp-native-build"
// RUN: not %clang -### -c -std=c++26 -fmodule-version=both %s -o %t/x.o 2>&1 \
// RUN:   | FileCheck %s --check-prefix=BAD
// BAD: error: invalid value 'both' in '-fmodule-version=both'

// -fnative-machine for another target: the options that choose the program's
// target, its system and its runtime are dropped, -O stays (4.5), -Xnative
// arguments come last.
// RUN: %clang -### -c -std=c++26 --target=aarch64-linux-gnu --sysroot=/sdk -O2 \
// RUN:   -march=armv8.2-a -DX=1 -fnative-target=x86_64-unknown-linux-gnu \
// RUN:   -Xnative -DNAT=1 -fnative-machine %s -o %t/x.o 2>&1 \
// RUN:   | FileCheck %s --check-prefix=CROSS
// CROSS: "-cc1" "-triple" "x86_64-unknown-linux-gnu" "-O2"
// CROSS-NOT: "/sdk"
// CROSS-NOT: "+v8.2a"
// CROSS-NOT: "-fnative-target
// CROSS-SAME: "-mrelocation-model" "pic"
// CROSS-SAME: "-D" "X=1"
// CROSS-SAME: "-D" "NAT=1"

// A compile for the native machine keeps the native libraries it is given:
// native code may call @native_consteval functions of what its target links.
// RUN: %clang -### -c -std=c++26 -freflection -ftoken-injection -fnative-machine \
// RUN:   -fnative-macro-lib=libg.so -fnative-module-file=g.n.pcm %s -o %t/x.o 2>&1 \
// RUN:   | FileCheck %s --check-prefix=LOADS
// LOADS: "-cc1"
// LOADS-SAME: "-fnative-macro-lib=libg.so"
// LOADS-SAME: "-fnative-module-file=g.n.pcm"

// Another target: the program's runtime library choice is dropped; a native
// MSVC target uses the platform's (as its configuration file says).
// RUN: %clang -### --target=x86_64-w64-windows-gnu --rtlib=compiler-rt \
// RUN:   -fnative-target=x86_64-pc-windows-msvc -fnative-machine -shared \
// RUN:   %t/x.obj -o %t/x.dll 2>&1 | FileCheck %s --check-prefix=RTLIB
// RTLIB: "-dll"
// RTLIB-NOT: clang_rt.builtins

// Program MSVC, native mingw: the program's MSVC default libraries are not
// recorded in the native objects; other -Xclang options stay.
// RUN: %clang -### --target=x86_64-pc-windows-msvc \
// RUN:   -fnative-target=x86_64-w64-windows-gnu -fnative-machine \
// RUN:   -Xclang --dependent-lib=msvcrtd -Xclang -fno-pch-timestamp -c %t/x.cpp \
// RUN:   -o %t/y.o 2>&1 | FileCheck %s --check-prefix=DEPLIB
// DEPLIB-NOT: --dependent-lib=msvcrtd
// DEPLIB: "-fno-pch-timestamp"
// DEPLIB-NOT: --dependent-lib=msvcrtd

// Another target: code generation stays (LTO, sanitizers, stack protection,
// profiles, debug information), and so do the language and preprocessor
// options; -m... options go, -mllvm too (4.5).
// RUN: %clang -### -c -std=c++26 --target=aarch64-linux-gnu -O2 -flto=thin \
// RUN:   -fsanitize=address -fstack-protector-strong -fprofile-instr-generate -g \
// RUN:   -mllvm -inline-threshold=1 -fno-rtti -fno-exceptions -I/inc \
// RUN:   -fnative-target=x86_64-unknown-linux-gnu -fnative-machine %s -o %t/x.o 2>&1 \
// RUN:   | FileCheck %s --check-prefix=CODEGEN
// CODEGEN: "-cc1" "-triple" "x86_64-unknown-linux-gnu" "-O2"
// CODEGEN-SAME: "-flto=thin"
// CODEGEN-SAME: "-debug-info-kind=constructor"
// CODEGEN-SAME: "-fprofile-instrument=clang"
// CODEGEN-SAME: "-I" "/inc"
// CODEGEN-SAME: "-stack-protector"
// CODEGEN-SAME: "-fno-rtti"
// CODEGEN-SAME: "-fsanitize=address"
// CODEGEN-NOT: "-inline-threshold=1"
// CODEGEN: "-x" "c++"

// The same MSVC target: the program's static C runtime becomes the DLL one
// of the same kind (4.5), given to the driver or as CMake gives it.
// RUN: %clang -### -c --target=x86_64-pc-windows-msvc -fms-runtime-lib=static_dbg \
// RUN:   -fnative-target=x86_64-pc-windows-msvc -fnative-machine %t/x.cpp -o %t/y.o 2>&1 \
// RUN:   | FileCheck %s --check-prefix=MSRT
// MSRT: "-cc1"
// MSRT-NOT: libcmt
// MSRT-SAME: "--dependent-lib=msvcrtd"
// MSRT-NOT: libcmt
// RUN: %clang -### -c --target=x86_64-pc-windows-msvc -D_MT \
// RUN:   -Xclang --dependent-lib=libcmt -fnative-target=x86_64-pc-windows-msvc \
// RUN:   -fnative-machine %t/x.cpp -o %t/y.o 2>&1 | FileCheck %s --check-prefix=MSRT2
// MSRT2: "-cc1"
// MSRT2-NOT: libcmt
// MSRT2-SAME: "-D" "_DLL"
// MSRT2-NOT: libcmt
// MSRT2-SAME: "--dependent-lib=msvcrt"
// MSRT2-NOT: libcmt

// The same target: everything stays; -fPIC is added.
// RUN: %clang -### -c -std=c++26 --target=x86_64-unknown-linux-gnu -O2 \
// RUN:   -fnative-machine %s -o %t/x.o 2>&1 | FileCheck %s --check-prefix=SAME
// SAME: "-cc1" "-triple" "x86_64-unknown-linux-gnu"
// SAME-SAME: "-O2"
// SAME-SAME: "-mrelocation-model" "pic"

// darwin and macos are one system (B25): the same machine, so the program's
// -mcpu stays.
// RUN: %clang -### -c --target=arm64-apple-macos14 -mcpu=apple-a14 \
// RUN:   -fnative-target=arm64-apple-darwin -fnative-machine %s -o %t/x.o 2>&1 \
// RUN:   | FileCheck %s --check-prefix=DARWIN
// DARWIN: "-cc1" "-triple" "arm64-apple-macosx14.0.0"
// DARWIN-SAME: "-target-cpu" "apple-a14"

// Module files under logical names: of this compile's version, of the other
// version; names without a suffix (std, modules of other projects) stay.
// RUN: %clang -### -c -std=c++26 -fmodule-version=native -fnative-machine \
// RUN:   -fmodule-file=util@for-native=u.pcm -fmodule-file=cfg@native=c.pcm \
// RUN:   -fmodule-file=geo=g.pcm -fmodule-file=std=std.pcm %s -o %t/x.o 2>&1 \
// RUN:   | FileCheck %s --check-prefix=NAMES
// NAMES: "-cc1"
// NAMES-DAG: "-fmodule-file=geo=g.pcm"
// NAMES-DAG: "-fmodule-file=std=std.pcm"
// NAMES-DAG: "-fmodule-file=cfg=c.pcm"
// NAMES-DAG: "-ftarget-import-file=util=u.pcm"

// -fnative-module-dir: a native interface compile copies its module file
// there; a compile for the program uses every module file in it.
// RUN: %clang -### -c -std=c++26 -fmodule-version=native -fnative-machine \
// RUN:   -fnative-module-dir=%t/nm %s -o %t/x.o 2>&1 | FileCheck %s --check-prefix=COPY -DDIR=%/t
// COPY: "-fgcpp-native-module-copy=[[DIR]]/nm"
// RUN: %clang -### -c -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fnative-module-dir=%t/nm %s -o %t/x.o 2>&1 | FileCheck %s --check-prefix=USE -DDIR=%/t
// USE: "-fnative-module-file=[[DIR]]/nm/a@native.pcm" "-fnative-module-file=[[DIR]]/nm/b@native.pcm"
// RUN: %clang -### -c -std=c++26 -fnative-machine -fnative-module-dir=%t/nm \
// RUN:   %s -o %t/x.o 2>&1 | FileCheck %s --check-prefix=NONE
// NONE-NOT: -fnative-module-file
// NONE-NOT: -fgcpp-native-module-copy
// A compile for the native machine that loads native libraries uses them too;
// a native interface compile that loads also copies its own.
// RUN: %clang -### -c -std=c++26 -fnative-machine -fnative-macro-lib=libg.so \
// RUN:   -fnative-module-dir=%t/nm %s -o %t/x.o 2>&1 | FileCheck %s --check-prefix=USE -DDIR=%/t
// RUN: %clang -### -c -std=c++26 -fmodule-version=native -fnative-machine \
// RUN:   -fnative-macro-lib=libg.so -fnative-module-dir=%t/nm %s -o %t/x.o 2>&1 \
// RUN:   | FileCheck %s --check-prefix=USE -DDIR=%/t
// RUN: %clang -### -c -std=c++26 -fmodule-version=native -fnative-machine \
// RUN:   -fnative-macro-lib=libg.so -fnative-module-dir=%t/nm %s -o %t/x.o 2>&1 \
// RUN:   | FileCheck %s --check-prefix=COPY -DDIR=%/t

int x;
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: rm -rf %t && mkdir -p %t/nm && touch %t/nm/b@native.pcm %t/nm/a@native.pcm %t/x.obj %t/x.cpp
// RUN: %clang -### -c -std=c++26 -fmodule-version=native %s -o %t/x.o 2>&1 \
// RUN:   | FileCheck %s --check-prefix=VERSION
// RUN: %clang -### -c -std=c++26 -fmodule-version=target %s -o %t/x.o 2>&1 \
// RUN:   | FileCheck %s --check-prefix=TARGET
// RUN: not %clang -### -c -std=c++26 -fmodule-version=both %s -o %t/x.o 2>&1 \
// RUN:   | FileCheck %s --check-prefix=BAD
// RUN: %clang -### -c -std=c++26 --target=aarch64-linux-gnu --sysroot=/sdk -O2 \
// RUN:   -march=armv8.2-a -DX=1 -fnative-target=x86_64-unknown-linux-gnu \
// RUN:   -Xnative -DNAT=1 -fnative-machine %s -o %t/x.o 2>&1 \
// RUN:   | FileCheck %s --check-prefix=CROSS
// RUN: %clang -### -c -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fnative-machine \
// RUN:   -fnative-macro-lib=libg.so -fnative-module-file=g.n.pcm %s -o %t/x.o 2>&1 \
// RUN:   | FileCheck %s --check-prefix=LOADS
// RUN: %clang -### --target=x86_64-w64-windows-gnu --rtlib=compiler-rt \
// RUN:   -fnative-target=x86_64-pc-windows-msvc -fnative-machine -shared \
// RUN:   %t/x.obj -o %t/x.dll 2>&1 | FileCheck %s --check-prefix=RTLIB
// RUN: %clang -### --target=x86_64-pc-windows-msvc \
// RUN:   -fnative-target=x86_64-w64-windows-gnu -fnative-machine \
// RUN:   -Xclang --dependent-lib=msvcrtd -Xclang -fno-pch-timestamp -c %t/x.cpp \
// RUN:   -o %t/y.o 2>&1 | FileCheck %s --check-prefix=DEPLIB
// RUN: %clang -### -c -std=c++26 --target=aarch64-linux-gnu -O2 -flto=thin \
// RUN:   -fsanitize=address -fstack-protector-strong -fprofile-instr-generate -g \
// RUN:   -mllvm -inline-threshold=1 -fno-rtti -fno-exceptions -I/inc \
// RUN:   -fnative-target=x86_64-unknown-linux-gnu -fnative-machine %s -o %t/x.o 2>&1 \
// RUN:   | FileCheck %s --check-prefix=CODEGEN
// RUN: %clang -### -c --target=x86_64-pc-windows-msvc -fms-runtime-lib=static_dbg \
// RUN:   -fnative-target=x86_64-pc-windows-msvc -fnative-machine %t/x.cpp -o %t/y.o 2>&1 \
// RUN:   | FileCheck %s --check-prefix=MSRT
// RUN: %clang -### -c --target=x86_64-pc-windows-msvc -D_MT \
// RUN:   -Xclang --dependent-lib=libcmt -fnative-target=x86_64-pc-windows-msvc \
// RUN:   -fnative-machine %t/x.cpp -o %t/y.o 2>&1 | FileCheck %s --check-prefix=MSRT2
// RUN: %clang -### -c -std=c++26 --target=x86_64-unknown-linux-gnu -O2 \
// RUN:   -fnative-machine %s -o %t/x.o 2>&1 | FileCheck %s --check-prefix=SAME
// RUN: %clang -### -c --target=arm64-apple-macos14 -mcpu=apple-a14 \
// RUN:   -fnative-target=arm64-apple-darwin -fnative-machine %s -o %t/x.o 2>&1 \
// RUN:   | FileCheck %s --check-prefix=DARWIN
// RUN: %clang -### -c -std=c++26 -fmodule-version=native -fnative-machine \
// RUN:   -fmodule-file=util@for-native=u.pcm -fmodule-file=cfg@native=c.pcm \
// RUN:   -fmodule-file=geo=g.pcm -fmodule-file=std=std.pcm %s -o %t/x.o 2>&1 \
// RUN:   | FileCheck %s --check-prefix=NAMES
// RUN: %clang -### -c -std=c++26 -fmodule-version=native -fnative-machine \
// RUN:   -fnative-module-dir=%t/nm %s -o %t/x.o 2>&1 | FileCheck %s --check-prefix=COPY -DDIR=%/t
// RUN: %clang -### -c -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -fnative-module-dir=%t/nm %s -o %t/x.o 2>&1 | FileCheck %s --check-prefix=USE -DDIR=%/t
// RUN: %clang -### -c -std=c++26 -fnative-machine -fnative-module-dir=%t/nm \
// RUN:   %s -o %t/x.o 2>&1 | FileCheck %s --check-prefix=NONE
// RUN: %clang -### -c -std=c++26 -fnative-machine -fnative-macro-lib=libg.so \
// RUN:   -fnative-module-dir=%t/nm %s -o %t/x.o 2>&1 | FileCheck %s --check-prefix=USE -DDIR=%/t
// RUN: %clang -### -c -std=c++26 -fmodule-version=native -fnative-machine \
// RUN:   -fnative-macro-lib=libg.so -fnative-module-dir=%t/nm %s -o %t/x.o 2>&1 \
// RUN:   | FileCheck %s --check-prefix=USE -DDIR=%/t
// RUN: %clang -### -c -std=c++26 -fmodule-version=native -fnative-machine \
// RUN:   -fnative-macro-lib=libg.so -fnative-module-dir=%t/nm %s -o %t/x.o 2>&1 \
// RUN:   | FileCheck %s --check-prefix=COPY -DDIR=%/t
