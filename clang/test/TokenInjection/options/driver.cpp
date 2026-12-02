// The driver forwards the token injection options to cc1.

// RUN: %clang -### -std=c++26 -fsyntax-only -ftoken-injection -fproc-macro \
// RUN:   -fmacro-lookup=lexical -ftoken-reflections -fmetaclass \
// RUN:   -fsplice-ctor-dtor -fnative-call -fnative-macro-lib=a.so \
// RUN:   -fnative-macro-lib=b.so %s 2>&1 | FileCheck %s
// CHECK: "-cc1"
// CHECK-SAME: "-ftoken-injection"
// CHECK-SAME: "-fproc-macro"
// CHECK-SAME: "-fmacro-lookup=lexical"
// CHECK-SAME: "-ftoken-reflections"
// CHECK-SAME: "-fdecorators"
// CHECK-SAME: "-fsplice-ctor-dtor"
// CHECK-SAME: "-fnative-call"
// CHECK-SAME: "-fnative-macro-lib=a.so"
// CHECK-SAME: "-fnative-macro-lib=b.so"

// RUN: %clang -### -std=c++26 -fsyntax-only %s 2>&1 | FileCheck --check-prefix=NONE %s
// NONE-NOT: "-ftoken-injection"
// NONE-NOT: "-fdecorators"
