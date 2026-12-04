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

// The dumps (T4-DUMP): -fdump-lang-<name> names <output base>.<name>, the
// output file without its extension or, without one, the input stem;
// -fdump-lang-<name>=<file> is forwarded.
// RUN: %clang -### -std=c++26 -fsyntax-only -ftoken-injection \
// RUN:   -fdump-lang-injection -fdump-lang-class-final %s 2>&1 \
// RUN:   | FileCheck --check-prefix=DUMP %s
// DUMP: "-cc1"
// DUMP-SAME: "-fdump-lang-injection=driver.injection"
// DUMP-SAME: "-fdump-lang-class-final=driver.class-final"
// RUN: %clang -### -std=c++26 -c -ftoken-injection -fdump-lang-injection \
// RUN:   -o out/x.o %s 2>&1 | FileCheck --check-prefix=DUMPO %s
// DUMPO: "-fdump-lang-injection=out/x.injection"
// RUN: %clang -### -std=c++26 -fsyntax-only -ftoken-injection \
// RUN:   -fdump-lang-injection=stdout %s 2>&1 \
// RUN:   | FileCheck --check-prefix=DUMPEQ %s
// DUMPEQ: "-fdump-lang-injection=stdout"
