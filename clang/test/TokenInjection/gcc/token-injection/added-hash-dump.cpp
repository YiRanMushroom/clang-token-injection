// Converted from gcc/testsuite/g++.dg/token-injection/added-hash-dump.C by dg2lit.py
// DG2LIT-MANUAL: dg-final scan-lang-dump (dump/assembler scan)
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note -fdump-lang-class-final=%t.class-final %s
// RUN: FileCheck %s --input-file=%t.class-final --strict-whitespace --match-full-lines
// expected-no-diagnostics
// -fdump-lang-class-final shows the content tag of each added member next
// to "added by" (symbol names of added members): functions, a static data
// member, a nested class; not a written member, an added virtual function
// or data member, or the members of the added nested class.

#include <meta>

struct D {
  int x = 1;
  int written () const { return x; }
  consteval {
    std::meta::queue_injection (^^{
      int f () const { return x + 1; }
      static inline int counter = 0;
      virtual int v () const { return 2; }
      int y = 3;
      struct N { int g () const { return 4; } };
    });
  }
};

// dg2lit: was { dg-final { scan-lang-dump {int f \(\) const \{\n    return x \+ 1;\n  \}  // added by <consteval-block> at [^\n]*added-hash-dump.C:14; tag inj2f47f25a6c8ab8c2\n} class-final } }
// dg2lit: was { dg-final { scan-lang-dump {static inline int counter = 0;  // added by <consteval-block> at [^\n]*:14; tag inj81b0559f14bc37b6\n} class-final } }
// dg2lit: was { dg-final { scan-lang-dump {virtual int v \(\) const \{\n    return 2;\n  \}  // added by <consteval-block> at [^\n]*:14\n} class-final } }
// dg2lit: was { dg-final { scan-lang-dump {int y = 3;  // added by <consteval-block> at [^\n]*:14\n} class-final } }
// dg2lit: was { dg-final { scan-lang-dump {struct N \{\n    int g \(\) const \{\n      return 4;\n    \}\n  \};  // added by <consteval-block> at [^\n]*:14; tag injec6d9da47ceb642c\n} class-final } }
// dg2lit: was { dg-final { scan-lang-dump {int written \(\) const \{\n    return x;\n  \}\n} class-final } }

// The dump.
// CHECK:;; -fdump-lang-class-final, format 1
// CHECK-NEXT:struct D {
// CHECK-NEXT:  int x = 1;
// CHECK-NEXT:  int written () const {
// CHECK-NEXT:    return x;
// CHECK-NEXT:  }
// CHECK-NEXT:  int f () const {
// CHECK-NEXT:    return x + 1;
// CHECK-NEXT:  }  // added by <consteval-block> at {{.*}}added-hash-dump.cpp:18; tag inj2f47f25a6c8ab8c2
// CHECK-NEXT:  static inline int counter = 0;  // added by <consteval-block> at {{.*}}added-hash-dump.cpp:18; tag inj81b0559f14bc37b6
// CHECK-NEXT:  virtual int v () const {
// CHECK-NEXT:    return 2;
// CHECK-NEXT:  }  // added by <consteval-block> at {{.*}}added-hash-dump.cpp:18
// CHECK-NEXT:  int y = 3;  // added by <consteval-block> at {{.*}}added-hash-dump.cpp:18
// CHECK-NEXT:  struct N {
// CHECK-NEXT:    int g () const {
// CHECK-NEXT:      return 4;
// CHECK-NEXT:    }
// CHECK-NEXT:  };  // added by <consteval-block> at {{.*}}added-hash-dump.cpp:18; tag injec6d9da47ceb642c
// CHECK-NEXT:};
