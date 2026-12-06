// Converted from gcc/testsuite/g++.dg/token-injection/deferred-region-template.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fproc-macro -fsyntax-only -Xclang -verify %s
// expected-no-diagnostics
// PROJECT DESIGN (user decision 2026-12-02): the part of a block of a
// function template that waits for the instantiation (it starts with a
// macro call that depends on a template parameter) is parsed at the
// instantiation as code of the template and substituted at once with the
// arguments.  So it behaves like the rest of the template: discarded
// branches of `if constexpr` are not instantiated, a requires-expression
// that does not hold is false, parameter packs are there.  Macro calls in
// it are expanded while it is parsed, with the arguments, which are known;
// typename stays optional.

#include <meta>

using seq = std::meta::token_sequence;

consteval seq getv(seq r, seq) { return ^^{ (\(r)).v }; } consteval getv!(this auto&&, ...) = getv;
consteval seq same(seq r, seq) { return ^^{ (\(r)) }; } consteval same!(this auto&&, ...) = same;
consteval seq decl_k(seq r, seq a) { return ^^{ int \tokens(a) = (\(r)).v; }; } consteval decl_k!(this auto&&, ...) = decl_k;

struct A { int v = 1; using type = long; static constexpr int n = 7; };
struct B { };

// The macro call is in a branch that is discarded.
template <class T> constexpr int f1(T t) {
  if constexpr (requires { t.v; }) return t.getv!();
  else return 0;
}
static_assert(f1(A{}) == 1 && f1(B{}) == 0);

// The branch is in the part that waits because of an earlier call.
template <class T> constexpr int f2(T t) {
  auto u = t.same!();
  if constexpr (requires { u.v; }) return u.v;
  else return 0;
}
static_assert(f2(A{}) == 1 && f2(B{}) == 0);

template <class T> constexpr int f3(T t) {
  auto u = t.same!();
  if constexpr (sizeof(T) > 100) static_assert(false, "too big");
  return 0;
}
static_assert(f3(A{}) == 0);

// Parameter packs.
template <class T, class... Ts> constexpr int p1(T t, Ts... ts) {
  int x = t.getv!();
  return x + sizeof...(Ts) + sizeof...(ts) + (ts + ... + 0);
}
static_assert(p1(A{}, 1, 2) == 8);
template <class... Ts> constexpr int p2(Ts... ts) { return (ts.getv!() + ...); }
static_assert(p2(A{}, A{}) == 2);
template <class T, class... Ts> constexpr int p3(T t, Ts... ts) {
  auto u = t.same!();
  return u.v + (ts.getv!() + ... + 0);
}
static_assert(p3(A{}, A{}, A{}) == 3);

// A macro call in the part that waits, on a variable declared there: it
// is expanded where it stands, and what it declares is seen after it.
template <class T> constexpr int m1(T t) {
  auto u = t.same!();
  u.decl_k!(k);
  auto w = u.same!();
  return k + w.v;
}
static_assert(m1(A{}) == 2);

// typename stays optional.
template <class T> constexpr int n1(T t) {
  auto u = t.same!();
  T::type x = 3;
  return sizeof(x) == sizeof(long) ? T::n : 0;
}
static_assert(n1(A{}) == 7);

// Expression macros and operator macros of the type of the argument.
consteval seq neg_impl(seq r, seq) { return ^^{ (-(\(r)).v) }; }
consteval seq plus_impl(seq, seq a) { return ^^{ 40 + 2 }; }
struct M {
  int v;
  friend consteval neg!(this const M&) = neg_impl;
  friend consteval operator+(const M&, const M&) = plus_impl;
};
template <class T> constexpr int e1(T t) {
  auto u = t.same!();
  int a = u.neg!();
  int b = (u + u) * 2;		// the tokens 40 + 2 replace u + u
  return a + b;
}
static_assert(e1(M{4}) == 80);
// The operator of another type is the ordinary one.
struct P { int v; constexpr P operator+(const P &o) const { return P{v + o.v}; } };
template <class T> constexpr int e2(T t) {
  auto u = t.same!();
  return (u + u).v * 2;
}
static_assert(e2(P{4}) == 16);

// Loops, and a block that waits inside one that waits.
template <class T> constexpr int l1(T t, int n) {
  int s = t.getv!();
  for (int i = 0; i < n; ++i)
    {
      auto u = t.same!();
      if constexpr (requires { u.none; }) s += u.none;
      else s += u.v;
    }
  return s;
}
static_assert(l1(A{}, 3) == 4);
