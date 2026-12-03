// Converted from gcc/testsuite/g++.dg/token-injection/macro-call-dependent-scope.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -fproc-macro %s -o %t
// RUN: %t
// Round 3 (user decision 2026-12-02): P::m!(...) with P a template
// parameter.  Decision (implementation): C::m!(...) for a class C means the
// macros that C or a base of it declares as friends under the name m, as
// obj.C::m!(...) does, but without a receiver; an expression macro among
// them is selected with the arguments only.  A dependent C waits like
// every macro call in a template.

#include <meta>
using seq = std::meta::token_sequence;

namespace lib_macros {
  consteval seq one(seq, seq) { return ^^{ 1 }; }
  consteval seq twice(seq r, seq a) { return ^^{ (\(r.size()) + (\(a)) * 2) }; }
}
consteval seq sum_impl(seq, seq a) { return ^^{ (\(a) + 1000) }; }
struct Lib {
  friend consteval seq lib_macros::one(seq, seq);
  friend consteval seq lib_macros::twice(seq, seq);
  [[=std::meta::macro_expr(^^sum_impl)]] friend decltype(auto) sum(int) = default;
};
struct Derived : Lib { };
struct Other {
  friend consteval seq lib_macros::one(seq, seq);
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
