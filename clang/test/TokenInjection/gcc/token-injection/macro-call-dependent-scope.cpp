// Converted from gcc/testsuite/g++.dg/token-injection/macro-call-dependent-scope.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -fproc-macro %s -o %t
// RUN: %t
// P::m!(...) with P a template parameter (spec 3.5, 3.7): C::m!(...) names
// the member macros of C (and of its bases). A dependent P is a necessarily
// dependent call: it waits for the instantiation.

#include <meta>
using seq = std::meta::token_sequence;

namespace lib_macros {
  consteval seq one(seq, seq) { return ^^{ 1 }; } consteval one!(...) = one;
  consteval seq twice(seq r, seq a) { return ^^{ (\(std::meta::reflect_constant(r.size())) + (\(a)) * 2) }; } consteval twice!(...) = twice;
}
consteval seq sum_impl(seq, seq a) { return ^^{ (\(a) + 1000) }; }
struct Lib {
  consteval one!(...) = lib_macros::one;
  consteval twice!(...) = lib_macros::twice;
  consteval sum!(int) = sum_impl;
};
struct Derived : Lib { };
struct Other {
  consteval one!(...) = lib_macros::one;
};

// Not dependent.
static_assert(Lib::one!() == 1);
static_assert(Lib::twice!(4) == 8);
static_assert(Derived::sum!(2) == 1002);

// Dependent: in a block, outside of a block, in a class template.
template <class P> int f1() { return P::one!() + P::twice!(10); }
template <class P> constexpr int vt = P::twice!(5);
template <class P> struct H { int g() { return P::sum!(1); } int d = P::one!(); };

int main() {
  if (f1<Lib>() != 21) return 1;
  if (f1<Derived>() != 21) return 2;
  if (vt<Lib> != 10) return 3;
  if (H<Lib>{}.g() != 1001 || H<Lib>{}.d != 1) return 4;
  if (Other::one!() != 1) return 5;
  return 0;
}
