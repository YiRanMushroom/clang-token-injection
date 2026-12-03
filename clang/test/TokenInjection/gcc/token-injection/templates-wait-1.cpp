// Converted from gcc/testsuite/g++.dg/token-injection/templates-wait-1.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -fproc-macro %s -o %t
// RUN: %t
// Macros in templates, round 3 (user decision 2026-12-02): every macro call
// in a template waits for the instantiation, whether or not it depends on
// a template parameter.  In a block of a function template (member
// functions of class templates, lambdas in them, generic lambdas) the call
// starts a deferred region: its block-level statement and the rest of the
// innermost block.  Elsewhere (default arguments, default member
// initializers, variable templates) the call waits as one expression.

#include <meta>
using seq = std::meta::token_sequence;

consteval seq two(seq, seq) { return ^^{ 2 }; }
consteval seq bad(seq, seq) { return ^^{ undeclared_thing }; }
consteval seq obr(seq, seq) { return std::meta::tokenize("{"); }
consteval seq cbr(seq, seq) { return std::meta::tokenize("}"); }
consteval seq id(seq, seq a) { return ^^{ (\(a)) }; }
struct W { int v; };
consteval seq opm(seq r, seq a) { return ^^{ W{(\(r)).v * 10 + (\(a)).v} }; }
[[=std::meta::macro_expr(^^opm)]] decltype(auto) operator+(W, W) = default;
constexpr auto ts = ^^{ 40 };

// Not instantiated: nothing is expanded, so no diagnostic.
template <class T> int never() { return bad!(); }
template <class T> int never2() { no_such_macro!(1); return 0; }

// Plain call, paired open and close brace macros, operator macro with
// operands that do not depend on a template parameter, token sequence
// variable.
template <class T> int f1() { return two!() + 1; }
template <class T> int f2() { int k = 0; obr!() k = 5; cbr!() return k; }
template <class T> int f3() { return (W{1} + W{2}).v; }
template <class T> int f4() { return ts! + 2; }

// Member function, default member initializer, default argument, variable
// template, generic lambda.
template <class T> struct C { int g() { return two!() * 2; } int d = two!(); };
template <class T> int f5(int x = two!()) { return x; }
template <class T> constexpr int vt = two!() + 5;

// Implicit captures of a lambda whose body waits: made from the tokens of
// the region.
template <class T> int f6() {
  int local = 3, other = 4;
  auto l = [&] { int k = id!(local); return k + other; };
  return l();
}
template <class T> struct M {
  int m = 6;
  int g() { return [=, this] { return id!(m) + 1; }(); }
};

// A token sequence variable whose value depends on a template parameter
// (known in the region).
template <int N> constexpr seq make() { return ^^{ N * 3 }; }
template <int N> int f7() { constexpr auto s = make<N>(); return s!; }

int main() {
  if (f1<int>() != 3) return 1;
  if (f2<int>() != 5) return 2;
  if (f3<int>() != 12) return 3;
  if (f4<int>() != 42) return 4;
  if (C<int>{}.g() != 4 || C<int>{}.d != 2) return 5;
  if (f5<int>() != 2) return 6;
  if (vt<int> != 7) return 7;
  auto gl = [](auto x) { return two!() + x; };
  if (gl(1) != 3) return 8;
  if (f6<int>() != 7) return 9;
  if (M<int>{}.g() != 7) return 10;
  if (f7<5>() != 15) return 11;
  return 0;
}
