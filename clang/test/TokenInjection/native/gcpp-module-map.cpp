// The driver's expansion of a CMake gcc-format module map for gcpp
// (recon/spec/behavior.md 4.5): the versions a unit provides are listed in
// <object>.gcpp-provides by the dependency scanner; the driver compiles the
// main version, runs itself for each other version, and merges the objects.

// RUN: rm -rf %t && split-file %s %t && cd %t

// Program build: the target version is the main compile; the native version
// for the target is an extra run, then a relocatable link.
// RUN: %clang -### --target=x86_64-linux-gnu -std=c++26 \
// RUN:   -fgcpp-module-map=a.modmap -c a.cppm -o a.o 2>&1 \
// RUN:   | FileCheck %s --check-prefix=PROG
// PROG: "-cc1"
// PROG-SAME: "-fmodule-output=bmi/m.pcm"
// PROG-SAME: "-fmodule-file=dep=bmi/dep.pcm"
// PROG-SAME: "-fnative-import-file=dep=bmi/dep@native.pcm"
// PROG-NOT: "-fgcpp-native-build"
// PROG: "-fgcpp-module-map=a.modmap"
// PROG-SAME: "-fgcpp-module-map-entry=m@native.for-target" "-o" "a.o.gcpp1.o"
// PROG: "-r" "-nostdlib" "-fuse-ld=lld" "--target=x86_64-unknown-linux-gnu" "-o" "a.o" "a.o" "a.o.gcpp1.o"

// The extra run compiles the native version for the target as native code.
// RUN: %clang -### --target=x86_64-linux-gnu -std=c++26 \
// RUN:   -fgcpp-module-map=a.modmap -fgcpp-module-map-entry=m@native.for-target \
// RUN:   -c a.cppm -o a.o 2>&1 | FileCheck %s --check-prefix=EXTRA
// EXTRA: "-cc1"
// EXTRA-SAME: "-fmodule-output=bmi/m@native.for-target.pcm"
// EXTRA-SAME: "-fgcpp-native-build"
// EXTRA-SAME: "-ftarget-import-file=dep=bmi/dep.pcm"
// EXTRA-SAME: "-fmodule-file=dep=bmi/dep@native.pcm"
// EXTRA-NOT: "-r" "-nostdlib"

// RUN: not %clang -### --target=x86_64-linux-gnu -std=c++26 \
// RUN:   -fgcpp-module-map=a.modmap -fgcpp-module-map-entry=nope \
// RUN:   -c a.cppm -o a.o 2>&1 | FileCheck %s --check-prefix=ENTRY
// ENTRY: error: the module map does not provide 'nope'

// RUN: not %clang -### --target=x86_64-linux-gnu -std=c++26 \
// RUN:   -fgcpp-module-map=missing.modmap -c a.cppm -o a.o 2>&1 \
// RUN:   | FileCheck %s --check-prefix=UNREAD
// UNREAD: error: cannot read the module map 'missing.modmap'

// Not yet on targets whose objects the driver does not merge.
// RUN: not %clang -### --target=x86_64-pc-windows-msvc -std=c++26 \
// RUN:   -fgcpp-module-map=a.modmap -c a.cppm -o a.o 2>&1 \
// RUN:   | FileCheck %s --check-prefix=WIN
// WIN: error: compiling one unit in several versions in one build (m, m@native.for-target) is not implemented for target 'x86_64-pc-windows-msvc' yet

// Native build of a target: a unit no version is needed of is compiled empty.
// RUN: %clang -### --target=x86_64-linux-gnu -std=c++26 -fgcpp-native-twin \
// RUN:   -fgcpp-module-map=b.modmap -c b.cpp -o b.o 2>&1 \
// RUN:   | FileCheck %s --check-prefix=EMPTY
// EMPTY: "-cc1"
// EMPTY-SAME: "b.o.gcpp-empty.cpp"
// EMPTY-NOT: "b.cpp"

// A native implementation unit: its path is a stamp the driver writes.
// RUN: %clang -### --target=x86_64-linux-gnu -std=c++26 -fgcpp-native-twin \
// RUN:   -fgcpp-module-map=c.modmap -c c.cpp -o c.o 2>&1 \
// RUN:   | FileCheck %s --check-prefix=IMPL
// RUN: test -f bmi/m@native.impl.0123456789ab.stamp
// IMPL: "-cc1"
// IMPL-SAME: "-fgcpp-native-build"
// IMPL-SAME: "-fmodule-file=m=bmi/m@native.pcm"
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
m@native.impl.0123456789ab bmi/m@native.impl.0123456789ab.stamp
m@native bmi/m@native.pcm
//--- c.o.gcpp-provides
P m@native.impl.0123456789ab
