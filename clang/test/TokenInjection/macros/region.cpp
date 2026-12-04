// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fproc-macro -fexperimental-new-constant-interpreter -fsyntax-only -verify %s

// Deferred regions (T3-DEPMAC, GCC "Macros in templates round 3" R1): in a
// block of a templated function, the statement that contains a macro call
// and the rest of the block wait for the instantiation and are parsed there
// with the template arguments known. Code before the region is checked at
// the definition.

#include <meta>

using seq = std::meta::token_sequence;

consteval seq bad(seq, seq) { return ^^{ undeclared_name; }; }
consteval seq twice(seq, seq a) { return ^^{ (\(a) + \(a)) }; }
consteval seq decl(seq, seq a) { return ^^{ int made = \(a); }; }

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
