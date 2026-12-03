// Converted from gcc/testsuite/g++.dg/token-injection/splice-expr-macro.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -fproc-macro %s -o %t
// RUN: %t
// Expression macros (macro_expr) splice too: overload resolution selects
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
  [[=std::meta::macro_expr(^^sum_impl)]] friend decltype(auto) add(const S&, int) = default;
  [[=std::meta::macro_expr(^^dbl_impl)]] friend decltype(auto) add(const S&, double) = default;
  [[=std::meta::macro_expr(^^pre_impl)]] friend decltype(auto) plus(const S&) = default;
  [[=std::meta::macro_expr(^^ty_impl)]] friend decltype(auto) ty(const S&) = default;
};
[[=std::meta::macro_expr(^^free_impl)]] decltype(auto) twice(int) = default;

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
