// recon/spec/behavior.md 4.6: the driver flags of the four compiles.
// -fmodule-version=native compiles the native version; -fnative-machine
// compiles for the native target with the native options; module files named
// by their logical names; -fnative-module-dir.

// RUN: rm -rf %t && mkdir -p %t/nm && touch %t/nm/b@native.pcm %t/nm/a@native.pcm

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

// -fnative-machine for another target: the program's target and
// code-generation options are dropped, -Xnative arguments come last.
// RUN: %clang -### -c -std=c++26 --target=aarch64-linux-gnu --sysroot=/sdk -O2 \
// RUN:   -march=armv8.2-a -DX=1 -fnative-target=x86_64-unknown-linux-gnu \
// RUN:   -Xnative -DNAT=1 -fnative-machine %s -o %t/x.o 2>&1 \
// RUN:   | FileCheck %s --check-prefix=CROSS
// CROSS: "-cc1" "-triple" "x86_64-unknown-linux-gnu"
// CROSS-NOT: "/sdk"
// CROSS-NOT: "-O2"
// CROSS-NOT: "-fnative-target
// CROSS-SAME: "-mrelocation-model" "pic"
// CROSS-SAME: "-D" "X=1"
// CROSS-SAME: "-D" "NAT=1"

// The same target: everything stays; -fPIC is added.
// RUN: %clang -### -c -std=c++26 --target=x86_64-unknown-linux-gnu -O2 \
// RUN:   -fnative-machine %s -o %t/x.o 2>&1 | FileCheck %s --check-prefix=SAME
// SAME: "-cc1" "-triple" "x86_64-unknown-linux-gnu"
// SAME-SAME: "-O2"
// SAME-SAME: "-mrelocation-model" "pic"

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
// RUN: %clang -### -c -std=c++26 -fmodule-file=cfg@native-for-program=c.pcm \
// RUN:   %s -o %t/x.o 2>&1 | FileCheck %s --check-prefix=PROGRAM
// PROGRAM: "-fnative-import-file=cfg=c.pcm"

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

int x;
