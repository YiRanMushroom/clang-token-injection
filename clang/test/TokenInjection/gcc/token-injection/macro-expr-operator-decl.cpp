// Converted from gcc/testsuite/g++.dg/token-injection/macro-expr-operator-decl.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -fproc-macro %s -o %t
// RUN: %t
// User decision 2026-12-04: operator macros are declared like named expression macros (R6), without `!`: template-head(opt) friend(opt) consteval operator-function-id ( parameter-list ) = impl ;

#include <meta>
#include <cstddef>

using seq = std::meta::token_sequence;

struct Bool { bool v; };
consteval seq or_impl(seq r, seq a) { return ^^{ Bool{ (\(r)).v || (\(a)).v } }; }
consteval operator or(Bool, Bool) = or_impl;
static_assert((Bool{false} or Bool{true}).v);
static_assert((Bool{false} || Bool{false}).v == false);

struct V { int x; };
consteval seq vnot_impl(seq r, seq) { return ^^{ (\(r)).x == 0 }; }
consteval operator!(V) = vnot_impl;
static_assert(!V{0} && !!V{0} == false);
consteval seq neg_impl(seq r, seq) { return ^^{ -(\(r)).x }; }
consteval operator-(V) = neg_impl;
consteval seq shl_impl(seq r, seq a) { return ^^{ (\(r)).x << (\(a)) }; }
consteval operator<<(V, int) = shl_impl;
static_assert(-V{3} == -3 && (V{1} << 4) == 16);
consteval seq cmp_impl(seq r, seq a) { return ^^{ (\(r)).x <=> (\(a)).x }; }
consteval operator<=>(V, V) = cmp_impl;
static_assert((V{1} <=> V{2}) < 0);

// In a class an operator macro is a friend (spec 3.6); the left operand is its first parameter.
struct Tup {
  int a, b;
  static consteval seq at_impl(seq r, seq a) { return ^^{ (\(r)).a * 10 + (\(a)) }; }
  friend consteval operator[](const Tup& t, std::size_t i) = at_impl;
};
constexpr Tup tp{4, 5};
static_assert(tp[2] == 42);

consteval seq comma_impl(seq r, seq a) { return ^^{ (\(r)).x + (\(a)).x }; }
consteval operator,(V, V) = comma_impl;
static_assert((V{1}, V{2}) == 3);

// A non-member operator() and operator=.
struct F { int k; };
consteval seq call_impl(seq r, seq a) { return ^^{ (\(r)).k * (\(a)) }; }
consteval operator()(F, int) = call_impl;
constexpr F f{3};
static_assert(f(5) == 15);
struct M { int v; };
consteval seq asg_impl(seq r, seq a) { return ^^{ (\(r)).v = (\(a)) * 2 }; }
consteval operator=(M&, int) = asg_impl;
constexpr int assign() { M m{0}; m = 21; return m.v; }
static_assert(assign() == 42);

// As friends in a class template, with a dependent implementation.
template <class T> consteval seq tplus_impl(seq r, seq a) { return ^^{ decltype(\(r)){ (\(r)).v + (\(a)).v } }; }
template <class T>
struct W {
  T v;
  friend consteval operator+(W, W) = tplus_impl<T>;
  static consteval seq times_impl(seq r, seq a) { return ^^{ W{ (\(r)).v * (\(a)).v } }; }
  friend consteval operator*(W a, W b) = times_impl;
};
static_assert((W<int>{1} + W<int>{2}).v == 3);
static_assert((W<int>{3} * W<int>{4}).v == 12);

// Templated operator macro at namespace scope.
template <class T> struct Box { T v; };
consteval seq box_impl(seq r, seq a) { return ^^{ (\(r)).v - (\(a)).v }; }
template <class T> consteval operator-(Box<T>, Box<T>) = box_impl;
static_assert((Box<int>{9} - Box<int>{4}) == 5);

// In a function template: selected at the instantiation.
template <class T> constexpr T sum(T a, T b) { return a + b; }
template <class T> constexpr auto prod(T a, T b) { return a * b; }

int main() {
  if (sum(W<long>{5}, W<long>{6}).v != 11) return 1;
  if (prod(W<long>{5}, W<long>{6}).v != 30) return 2;
  if ((Box<long>{7} - Box<long>{2}) != 5) return 3;
}
