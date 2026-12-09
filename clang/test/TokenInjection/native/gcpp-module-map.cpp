// The driver's expansion of a CMake gcc-format module map for gcpp
// (recon/spec/behavior.md 4.5): the versions a unit provides are listed in
// <object>.gcpp-provides by the dependency scanner; the driver compiles the
// main version, runs itself for each other version, and merges the objects.

// RUN: rm -rf %t && split-file %s %t && cd %t

// Program build: the native version for the target is compiled first, to
// bitcode, by a run of the driver; the compile of the target version links it
// in (one object, on every target).
// RUN: %clang -### --target=x86_64-linux-gnu -std=c++26 \
// RUN:   -fgcpp-module-map=a.modmap -c a.cppm -o a.o 2>&1 \
// RUN:   | FileCheck %s --check-prefix=PROG
// PROG: "-fgcpp-module-map=a.modmap"
// PROG-SAME: "-fgcpp-module-map-entry=m@native.for-target" "-emit-llvm" "-o" "a.o.gcpp1.bc"
// PROG: "-cc1"
// PROG-SAME: "-fmodule-file=dep=bmi/dep.pcm"
// PROG-SAME: "-fmodule-output=bmi/m.pcm"
// PROG-SAME: "-mlink-bitcode-file" "a.o.gcpp1.bc"
// PROG-SAME: "-fnative-import-file=dep=bmi/dep@native.pcm"
// PROG-NOT: "-fgcpp-native-build"

// The extra run compiles the native version for the target as native code.
// RUN: %clang -### --target=x86_64-linux-gnu -std=c++26 \
// RUN:   -fgcpp-module-map=a.modmap -fgcpp-module-map-entry=m@native.for-target \
// RUN:   -c a.cppm -o a.o 2>&1 | FileCheck %s --check-prefix=EXTRA
// EXTRA: "-cc1"
// EXTRA-SAME: "-fmodule-file=dep=bmi/dep@native.pcm"
// EXTRA-SAME: "-fmodule-output=bmi/m@native.for-target.pcm"
// EXTRA-SAME: "-fgcpp-native-build"
// EXTRA-SAME: "-ftarget-import-file=dep=bmi/dep.pcm"
// EXTRA-NOT: "-mlink-bitcode-file"

// RUN: not %clang -### --target=x86_64-linux-gnu -std=c++26 \
// RUN:   -fgcpp-module-map=a.modmap -fgcpp-module-map-entry=nope \
// RUN:   -c a.cppm -o a.o 2>&1 | FileCheck %s --check-prefix=ENTRY
// ENTRY: error: the module map does not provide 'nope'

// RUN: not %clang -### --target=x86_64-linux-gnu -std=c++26 \
// RUN:   -fgcpp-module-map=missing.modmap -c a.cppm -o a.o 2>&1 \
// RUN:   | FileCheck %s --check-prefix=UNREAD
// UNREAD: error: cannot read the module map 'missing.modmap'

// The same on Windows.
// RUN: %clang -### --target=x86_64-pc-windows-msvc -std=c++26 \
// RUN:   -fgcpp-module-map=a.modmap -c a.cppm -o a.o 2>&1 \
// RUN:   | FileCheck %s --check-prefix=WIN
// WIN: "-fgcpp-module-map-entry=m@native.for-target" "-emit-llvm" "-o" "a.o.gcpp1.bc"
// WIN: "-cc1" "-triple" "x86_64-pc-windows-msvc
// WIN-SAME: "-mlink-bitcode-file" "a.o.gcpp1.bc"

// Native build of a target: a unit no version is needed of is compiled empty.
// RUN: %clang -### --target=x86_64-linux-gnu -std=c++26 -fgcpp-native-twin \
// RUN:   -fgcpp-module-map=b.modmap -c b.cpp -o b.o 2>&1 \
// RUN:   | FileCheck %s --check-prefix=EMPTY
// EMPTY: "-cc1"
// EMPTY-SAME: "b.o.gcpp-empty.cpp"
// EMPTY-NOT: "b.cpp"

// An implementation unit of the native version: no module file; the
// version is named by the scanner only.
// RUN: %clang -### --target=x86_64-linux-gnu -std=c++26 -fgcpp-native-twin \
// RUN:   -fgcpp-module-map=c.modmap -c c.cpp -o c.o 2>&1 \
// RUN:   | FileCheck %s --check-prefix=IMPL
// IMPL: "-cc1"
// IMPL-SAME: "-fmodule-file=m=bmi/m@native.pcm"
// IMPL-SAME: "-fgcpp-native-build"
// IMPL-NOT: "-fmodule-output=

//--- a.cppm
export module m;
//--- a.modmap
$root .
m bmi/m.pcm
m@native.for-target bmi/m@native.for-target.pcm
dep bmi/dep.pcm
dep@native bmi/dep@native.pcm
//--- a.o.gcpp-provides
P m
P m@native.for-target
//--- b.cpp
int f();
//--- b.modmap
$root .
//--- b.o.gcpp-provides
//--- c.cpp
module m;
//--- c.modmap
$root .
m@native bmi/m@native.pcm
//--- c.o.gcpp-provides
P m@native.impl
