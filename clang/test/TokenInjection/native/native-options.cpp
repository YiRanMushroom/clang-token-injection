// recon/spec/behavior.md 4.5, options of the native build: the driver gives
// the front end the program's language options (every native build), its
// preprocessor options (the modules built natively), every other option
// (only for a native build for the program's target), -fnative-target and
// the -Xnative arguments (last on every native compile and link).

// RUN: %clang -### -c -std=c++26 -freflection -O2 -g -DX=1 -Iinc -UY \
// RUN:   -fnative-target=x86_64-w64-windows-gnu -Xnative -lsqlite3 \
// RUN:   -Xnative -L/opt/sqlite/lib -fgcpp-native-twin -fgcpp-bmi-dir=bmi \
// RUN:   -fgcpp-scan-sources=cc.json -fnative-library-dir=dlls \
// RUN:   %s -o %t.o 2>&1 | FileCheck %s

// CHECK: "-cc1"
// CHECK-SAME: "-fnative-target=x86_64-w64-windows-gnu"
// CHECK-SAME: "-fgcpp-native-twin" "-fgcpp-scan-sources=cc.json" "-fgcpp-bmi-dir=bmi" "-fnative-library-dir=dlls"
// CHECK-SAME: "-fnative-extra-arg=-lsqlite3" "-fnative-extra-arg=-L/opt/sqlite/lib"
// CHECK-SAME: "-fnative-compile-arg=-std=c++26"
// CHECK-SAME: "-fnative-preprocessor-arg=-D" "-fnative-preprocessor-arg=X=1"
// CHECK-SAME: "-fnative-preprocessor-arg=-I" "-fnative-preprocessor-arg=inc"
// CHECK-SAME: "-fnative-preprocessor-arg=-U" "-fnative-preprocessor-arg=Y"
// CHECK-SAME: "-fnative-program-arg=-O2"
// CHECK-SAME: "-fnative-program-arg=-g"
// CHECK-NOT: "-fnative-program-arg=-c"
// CHECK-NOT: "-fnative-program-arg=-o"
// CHECK-NOT: "-fnative-program-arg=-Xnative"
// CHECK-NOT: "-fnative-program-arg=-fnative-
// CHECK-NOT: "-fnative-program-arg=-fgcpp-

// Without the language extensions, nothing for native builds.
// RUN: %clang -### -c -O2 %s -o %t.o 2>&1 | FileCheck %s --check-prefix=PLAIN
// PLAIN-NOT: -fnative-
