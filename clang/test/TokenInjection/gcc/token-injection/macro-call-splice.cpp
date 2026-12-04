// Converted from gcc/testsuite/g++.dg/token-injection/macro-call-splice.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -fproc-macro %s -o %t
// RUN: %t
// clang: needs dependent splice macro calls outside deferred regions (the
// variable template vt; T3-DEPMAC); the other cases: TokenInjection/macros/splice-call.cpp.
// XFAIL: *
// Round 3 (user decision 2026-12-02): call forms [: M :]!(...),
// expr.[: M :]!(...), expr->[: M :]!(...), where M is a reflection of a
// macro (of a raw-token macro, or of the implementation of an expression
// macro).  A splice that does not depend on a template parameter is
// resolved at once; one that does waits like every macro call in a
// template.  The macro is called on the tokens as a raw-token macro.
// Recognition: a balanced splice-specifier followed by '!' and '(', '['
// or '{'.

#include <meta>
using seq = std::meta::token_sequence;

consteval seq twice(seq, seq a) { return ^^{ ((\(a)) * 2) }; }
consteval seq getv(seq r, seq) { return ^^{ (\(r)).v }; }
consteval seq getp(seq r, seq) { return ^^{ (\(r))->v }; }
consteval seq setv(seq r, seq a) { return ^^{ (\(r)).v = \(a); }; }
consteval seq add_impl(seq, seq a) { return ^^{ (\(a) + 100) }; }
consteval add!(int) = add_impl;
struct S { int v; };

// Not dependent: resolved at once.
constexpr std::meta::info M = ^^twice;
static_assert([:M:]!(21) == 42);
static_assert([:^^twice:]![1 + 1] == 4);
constexpr S s{5};
static_assert(s.[:^^getv:]!() == 5);
static_assert((&s)->[:^^getp:]!() == 5);
// The reflection of an annotated expression macro: its implementation,
// called on the tokens (no selection by type).
static_assert([:^^add:]!(1) == 101);

// A macro reflection as a template argument.
template <std::meta::info F> int f1(int x) { return [:F:]!(x); }
template <std::meta::info F> struct H { int g(S t) { return t.[:F:]!(); } };
template <std::meta::info F> int f2(S t) { [:F:]!(t, 9); return t.v; }
consteval seq set2(seq, seq a) {
  auto p = std::meta::split_commas(a);
  return ^^{ \(p[0]).v = \(p[1]); };
}
template <std::meta::info F> constexpr int vt = [:F:]!(3);

// The meaning of '!' after a splice that is not a call is unchanged.
constexpr std::meta::info B = ^^s;
static_assert(!([:B:].v != 5));
static_assert(![:^^s:].v == false);
constexpr bool t1 = [:B:].v != 4;

int main() {
  if (f1<^^twice>(4) != 8) return 1;
  if (H<^^getv>{}.g(S{7}) != 7) return 2;
  if (f2<^^set2>(S{1}) != 9) return 3;
  if (vt<^^twice> != 6) return 4;
  int k = 3;
  S u{2};
  u.[:^^setv:]!(k + 1);
  if (u.v != 4) return 5;
  if (!t1) return 6;
  return 0;
}
