// recon/spec/behavior.md 4.5, options of the native build: the driver gives
// the front end the program's language options (every native build), its
// preprocessor options (the modules built natively), its other compile
// options (-O, -g) except those that choose the target, its system and its
// runtime, those and the rest (only for a native build for the program's
// target), -fnative-target and the -Xnative arguments (last on every native
// compile and link).

// RUN: %clang -### -c -std=c++26 -freflection -O2 -g -DX=1 -Iinc -UY -march=x86-64-v2 \
// RUN:   -fnative-target=x86_64-w64-windows-gnu -Xnative -lsqlite3 \
// RUN:   -Xnative -L/opt/sqlite/lib -fnative-library-dir=dlls \
// RUN:   %s -o %t.o 2>&1 | FileCheck %s

// CHECK: "-cc1"
// CHECK-SAME: "-fnative-target=x86_64-w64-windows-gnu"
// CHECK-SAME: "-fnative-library-dir=dlls"
// CHECK-SAME: "-fnative-extra-arg=-lsqlite3" "-fnative-extra-arg=-L/opt/sqlite/lib"
// CHECK-SAME: "-fnative-compile-arg=-std=c++26"
// CHECK-SAME: "-fnative-preprocessor-arg=-D" "-fnative-preprocessor-arg=X=1"
// CHECK-SAME: "-fnative-preprocessor-arg=-I" "-fnative-preprocessor-arg=inc"
// CHECK-SAME: "-fnative-preprocessor-arg=-U" "-fnative-preprocessor-arg=Y"
// CHECK-SAME: "-fnative-compile-arg=-O2"
// CHECK-SAME: "-fnative-compile-arg=-g"
// CHECK-SAME: "-fnative-program-arg=-march=x86-64-v2"
// CHECK-NOT: "-fnative-program-arg=-c"
// CHECK-NOT: "-fnative-program-arg=-o"
// CHECK-NOT: "-fnative-program-arg=-Xnative"
// CHECK-NOT: "-fnative-program-arg=-fnative-
// CHECK-NOT: "-fnative-program-arg=-fgcpp-

// Without the language extensions, nothing for native builds.
// RUN: %clang -### -c -O2 %s -o %t.o 2>&1 | FileCheck %s --check-prefix=PLAIN
// PLAIN-NOT: -fnative-

// What this compilation produces is its own: no action option (-S,
// -emit-llvm, -emit-ast, ...) reaches a native build, whose link
// -emit-llvm broke (SWEEP-NATIVE-BUGS).
// RUN: %clang -### -S -emit-llvm -freflection %s -o %t.ll 2>&1 | FileCheck %s --check-prefix=ACTION
// RUN: %clang -### -emit-ast -freflection %s -o %t.ast 2>&1 | FileCheck %s --check-prefix=ACTION
// RUN: %clang -### -c -emit-llvm -freflection %s -o %t.bc 2>&1 | FileCheck %s --check-prefix=ACTION
// ACTION:     "-cc1"
// ACTION-NOT: "-fnative-{{[a-z]+}}-arg=-emit-
// ACTION-NOT: "-fnative-{{[a-z]+}}-arg=-S"
// ACTION-NOT: "-fnative-{{[a-z]+}}-arg=-c"

// Which symbols a shared object exports is not a native build's: the native
// code is in several shared objects, which see each other as one program.
// RUN: %clang -### -c -freflection -fvisibility=hidden -fvisibility-inlines-hidden \
// RUN:   -fvisibility-global-new-delete=force-hidden %s -o %t.o 2>&1 \
// RUN:   | FileCheck %s --check-prefix=VISIBILITY
// VISIBILITY:     "-cc1"
// VISIBILITY-NOT: "-fnative-{{[a-z]+}}-arg=-fvisibility
// The native version of a module, compiled for the native machine, too.
// RUN: %clang -### -c -freflection -fmodule-version=native -fnative-machine \
// RUN:   -fvisibility=hidden -fvisibility-inlines-hidden %s -o %t.o 2>&1 \
// RUN:   | FileCheck %s --check-prefix=VISIBILITY-NATIVE
// VISIBILITY-NATIVE:     "-cc1"
// VISIBILITY-NATIVE-NOT: "-fvisibility
