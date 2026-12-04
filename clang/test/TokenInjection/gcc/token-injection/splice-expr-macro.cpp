// Converted from gcc/testsuite/g++.dg/token-injection/splice-expr-macro.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -fproc-macro %s -o %t
// RUN: %t
// Expression macros splice too: overload resolution selects
// the implementation, then its tokens replace the call (receiver included)
// and parsing goes on from there.
#include <meta>
using seq = std::meta::token_sequence;

consteval seq sum_impl(seq r, seq a) { return ^^{ \(r).v + \(a) }; }
consteval seq dbl_impl(seq r, seq a) { return ^^{ \(r).v * 2.0 + \(a) }; }
consteval seq pre_impl(seq r, seq) { return ^^{ \(r).v + }; }
consteval seq ty_impl(seq r, seq) { return ^^{ decltype(\(r).v) }; }
consteval seq free_impl(seq, seq a) { return ^^{ \(a) + \(a) }; }

struct S {
  int v;
  friend consteval add!(this const S&, int) = sum_impl;
  friend consteval add!(this const S&, double) = dbl_impl;
  friend consteval plus!(this const S&) = pre_impl;
  friend consteval ty!(this const S&) = ty_impl;
};
consteval twice!(int) = free_impl;

constexpr S s{3};
static_assert(s.add!(1) == 4);
static_assert(s.add!(1) * 2 == 5);		// s.v + 1 * 2
static_assert((s.add!(1)) * 2 == 8);
static_assert(s.add!(1.0) == 7.0);		// overload selection as before
static_assert(s.plus!() 4 == 7);
static_assert(twice!(2) * 3 == 8);		// 2 + 2 * 3
constexpr int f() { s.ty!() x = 2; return x + s.plus!() 1; }
static_assert(f() == 6);

// Dependent calls are deferred; the same splicing happens at instantiation.
template <class T> constexpr int g(T t) { return t.add!(1) * 2; }
static_assert(g(s) == 5);
template <class T> constexpr int h(T t) { t.ty!() x = 2; return x + t.plus!() 1; }
static_assert(h(s) == 6);

int main() {}
