// Converted from gcc/testsuite/g++.dg/token-injection/added-hash-vectors.C by dg2lit.py
// REQUIRES: cxx-stdlib
// REQUIRES: target={{x86_64-.*-linux.*}}
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -O0 -S -o - %s | FileCheck %s
// Symbol names of added members: the test vectors of the specification in
// IMPLEMENTATION_NOTES ("Symbol names of added members"), for the Clang
// port.  The tags depend only on the tokens of each member-declaration:
// not on this file's name, the lines, the spacing, the order of the
// additions or the class.

#include <meta>

constexpr std::meta::info t = ^^long;
constexpr double tenth = 0.1;

struct V {
  int x = 1;
  consteval {
    std::meta::queue_injection (^^{
      // Example 3: an entity token, an alternative token, digraphs, a
      // character and a floating literal.
      \(t) h (bool a, bool b) const <% return a and b ? 'a' : 1.5f; %>
      // Example 1.
      int f () const { return x + 1; }
      // Example 2.
      static inline int counter = 0;
      // Example 5: an interpolated constant is a splice of its reflection;
      // the value enters as the bits of its target representation
      // (Itanium <float>), not as decimal.
      double k () const { return \(std::meta::reflect_constant(tenth)); }
      // Not a vector: a long double literal (x86 80-bit format).
      long double ld () const { return 1.5L; }
    });
  }
};

// The same tokens added to another class: the same tag.
struct W {
  int x = 2;
  consteval {
    std::meta::queue_injection (^^{ int f () const { return x+1; }; });
  }
};

int
use (V &v, W &w)
{
  return v.f () + int (v.h (true, false)) + V::counter + w.f ()
	 + int (v.k ()) + int (v.ld ());
}

// dg2lit: was { dg-final { scan-assembler "_ZNK1V1fB19inj2f47f25a6c8ab8c2Ev:" } }
// dg2lit: was { dg-final { scan-assembler "_ZN1V7counterB19inj81b0559f14bc37b6E:" } }
// dg2lit: was { dg-final { scan-assembler "_ZNK1V1hB19inj7d9180c260564f81Ebb:" } }
// dg2lit: was { dg-final { scan-assembler "_ZNK1W1fB19inj2f47f25a6c8ab8c2Ev:" } }
// dg2lit: was { dg-final { scan-assembler "_ZNK1V1kB19injf6ec1b676d17fa39Ev:" } }

// CHECK-DAG: _ZNK1V1fB19inj2f47f25a6c8ab8c2Ev:
// CHECK-DAG: _ZN1V7counterB19inj81b0559f14bc37b6E:
// CHECK-DAG: _ZNK1V1hB19inj7d9180c260564f81Ebb:
// CHECK-DAG: _ZNK1W1fB19inj2f47f25a6c8ab8c2Ev:
// CHECK-DAG: _ZNK1V1kB19injf6ec1b676d17fa39Ev:
// GCC: the long double literal as its x86 80-bit pattern.
// CHECK-DAG: _ZNK1V2ldB19inj0d9e4e52f3ce7666Ev:
