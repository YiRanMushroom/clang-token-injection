// Converted from gcc/testsuite/g++.dg/token-injection/plain-form-macros-only.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fproc-macro -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// PROJECT DESIGN (user decision 2026-12-02): `name!(...)` looks for macros
// only.  An entity of the same name that is not a function (a variable, a
// type, a data member) does not hide a macro of an enclosing namespace.

#include <meta>

using seq = std::meta::token_sequence;

consteval seq dbl(seq, seq a) { return ^^{ ((\(a)) * 2) }; } consteval dbl!(...) = dbl;

constexpr int r1() { int dbl = 5; return dbl!(dbl); }
static_assert(r1() == 10);

constexpr int r2() { struct dbl { }; return dbl!(4); }
static_assert(r2() == 8);

struct S {
  int dbl = 5;
  constexpr int f() const { return dbl!(dbl); }		// the data member is ignored
  int g() const { return 0; }
  static constexpr int h() { return 1; }
};
static_assert(S{}.f() == 10);

namespace inner {
  int dbl;
  static_assert(dbl!(3) == 6);
  namespace deeper {
    constexpr int dbl = 1;
    static_assert(dbl!(dbl) == 2);
  }
}

// A nearer macro hides; a function is not a candidate and hides nothing
// (spec 3.5).
namespace nearer {
  consteval seq dbl(seq, seq a) { return ^^{ ((\(a)) * 20) }; } consteval dbl!(...) = dbl;
  static_assert(dbl!(1) == 20);
}
namespace fn {
  int dbl(int);
  static_assert(dbl!(1) == 2);
}

// With no macro anywhere, the error names what was found.
constexpr int r3() { int nomacro = 1; return nomacro!(); }	// expected-error {{there is no macro 'nomacro!'}}
