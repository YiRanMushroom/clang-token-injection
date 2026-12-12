// Converted from gcc/testsuite/g++.dg/token-injection/operator-template-reparse.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -fproc-macro %s -o %t
// RUN: %t
// Operator macros in function templates (spec 3.7, Operators; 3.6): a
// type-dependent operator expression is a dependent expression; an
// instantiation that selects an operator macro for it expands the macro
// there, and the result is one operand (as if in parentheses).
// Instantiations that select no operator macro are untouched.
#include <meta>
using seq = std::meta::token_sequence;

struct W { int v; };
consteval seq inc_impl(seq r, seq) { return ^^{ \(r).v + 1 }; }
consteval operator++(W, int) = inc_impl;
consteval seq sub_impl(seq r, seq a) { return ^^{ \(r).v - \(a).v }; }
consteval operator-(W, W) = sub_impl;
consteval seq neg_impl(seq r, seq) { return ^^{ 0 - \(r).v }; }
consteval operator-(W) = neg_impl;
consteval seq idx_impl(seq r, seq a) { return ^^{ \(r).v * 10 + \(a) }; }
struct X { int v; friend consteval operator[](const X&, int) = idx_impl; };
consteval seq asg_impl(seq r, seq a) { return ^^{ \(r).v = \(a) }; }
struct Y { int v; friend consteval operator+=(Y&, int) = asg_impl; };

constexpr W w5{5}, w3{3};
// Outside of a template: w5.v + 1 * 2.
static_assert(w5++ * 2 == 7);
// Inside: (w5.v + 1) * 2.
template <class T> constexpr int g1(T a) { return a++ * 2; }
static_assert(g1(w5) == 12);
static_assert(g1(5) == 10);			// no macro selected
template <class T> constexpr int g2(T a, T b) { int k = 3; return k * (a - b) + -a * 2; }
static_assert(g2(w5, w3) == 3 * (5 - 3) + 0 - 5 * 2);
static_assert(g2(5, 3) == -4);
template <class T> constexpr int g3(T x) { int r = x[2] * 2; return r; }
static_assert(g3(X{4}) == 84);
template <class T> constexpr int g4(T y) { y += 2 + 3; return y.v; }
static_assert(g4(Y{1}) == 5);

// The statements around the one with the operator.
template <class T> constexpr int g5(T a) {
  int before = 10;
  int mid = a++ * 2;
  int after = mid + before;
  return after;
}
static_assert(g5(w5) == 22 and g5(1) == 12);

// A nested block; loop context.
template <class T> constexpr int g6(T a) {
  int n = 0;
  for (int i = 0; i < 3; ++i) { if (i == 2) break; n += a++ * 2; }
  return n;
}
static_assert(g6(w5) == 24 and g6(1) == 6);

// A statement inside a larger one.
template <class T> constexpr int g7(T a, bool c) { if (c) return a++ * 2; return 0; }
static_assert(g7(w5, true) == 12 and g7(w5, false) == 0);

// Lambda body; member function of a class template; deduced return type.
template <class T> constexpr int g8(T a) { auto l = [=] { return a++ * 2; }; return l(); }
static_assert(g8(w5) == 12);
template <class T> struct H { T t; constexpr int f() { return t++ * 2; } };
static_assert(H<W>{{5}}.f() == 12 and H<int>{5}.f() == 10);
template <class T> constexpr auto g9(T a) { return a++ * 2.0; }
static_assert(g9(w5) == 12.0 and g9(5) == 10.0);

// One template, with and without a macro.
template <class T> constexpr int g10(T a, T b) { auto d = a - b; return d * 2; }
static_assert(g10(w5, w3) == 4 and g10(7, 3) == 8);

int main() {
  W w{2};
  if (g1(w) != 6 || g5(w) != 16) __builtin_abort();
}
