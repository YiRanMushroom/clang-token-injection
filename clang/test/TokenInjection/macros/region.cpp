// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fproc-macro -fexperimental-new-constant-interpreter -fsyntax-only -verify %s

// Deferred regions (T3-DEPMAC, GCC "Macros in templates round 3" R1): in a
// block of a templated function, the statement that contains a macro call
// and the rest of the block wait for the instantiation and are parsed there
// with the template arguments known. Code before the region is checked at
// the definition.

#include <meta>

using seq = std::meta::token_sequence;

consteval seq bad(seq, seq) { return ^^{ undeclared_name; }; } consteval bad!(...) = bad;
consteval seq twice(seq, seq a) { return ^^{ (\(a) + \(a)) }; } consteval twice!(...) = twice;
consteval seq decl(seq, seq a) { return ^^{ int made = \(a); }; } consteval decl!(...) = decl;

// Never instantiated: the region gives no diagnostic, the code before it
// does.
template <class T> void n1() { int x = 0; bad!(); }
template <class T> void n2() { x; bad!(); } // expected-error {{use of undeclared identifier 'x'}}
template <class T> void n3() { if (true) { bad!(); } f(); } // expected-error {{use of undeclared identifier 'f'}}

// Locals before the region, nested blocks, a declaration made by an
// expansion, a loop, a lambda body.
template <class T> constexpr int f(T t) {
  int a = 1;
  if (t > 0) { int b = twice!(t); a += b; }
  decl!(t + 1);
  for (int i = 0; i < 2; ++i) a += twice!(i);
  auto l = [&](int k) { return twice!(k) + a; };
  return a + made + l(1);
}
static_assert(f(3) == 9 + 4 + 11);

// A member function of a class template, a generic lambda outside of a
// template, a switch.
template <class T> struct S { constexpr int g(T v) { return twice!(v); } };
static_assert(S<int>{}.g(5) == 10);
constexpr auto gl = [](auto v) { return twice!(v); };
static_assert(gl(7) == 14);
template <class T> constexpr int sw(T v) {
  switch (v) {
  case 1: return twice!(v);
  default: break;
  }
  return 0;
}
static_assert(sw(1) == 2 && sw(2) == 0);

// A macro call on a local declared in the region, whose expansion is a
// declaration: each statement of the region is substituted as soon as it
// is parsed, so the local is known to the next one.
consteval seq same(seq r, seq) { return ^^{ (\(r)) }; } consteval same!(this auto&&, ...) = same;
consteval seq decl_v(seq r, seq a) { return ^^{ int \tokens(a) = (\(r)).v; }; } consteval decl_v!(this auto&&, ...) = decl_v;
struct HasV { int v = 4; };
template <class T> constexpr int m1(T t) {
  auto u = t.same!();
  u.decl_v!(k);
  auto w = u.same!();
  return k + w.v;
}
static_assert(m1(HasV{}) == 8);

// An operator mark probes only the branch of an if constexpr that the
// instantiation keeps: the discarded one is never substituted.
template <class T> struct NoInst { static_assert(sizeof(T) == 0); static int *f(); };
template <class T> constexpr int ic(T v) {
  if constexpr (sizeof(T) < 100) return 1;
  else return *NoInst<T>::f() + v;
}
static_assert(ic(1) == 1);
