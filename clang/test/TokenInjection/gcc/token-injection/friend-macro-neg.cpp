// Converted from gcc/testsuite/g++.dg/token-injection/friend-macro-neg.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fproc-macro -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// PROJECT DESIGN (user decisions 2026-12-02): a member macro is an error;
// an expression macro is declared `= default` and has no body.

#include <meta>

using seq = std::meta::token_sequence;

consteval auto impl(seq, seq) -> seq { return ^^{ 1 }; }

[[=std::meta::macro_expr(^^impl)]] decltype(auto) nodef(int);
[[=std::meta::macro_expr(^^impl)]] decltype(auto) body(int) { return 1; }

struct S {
  [[=std::meta::macro_expr(^^impl)]] decltype(auto) mem(int) const = default;
  [[=std::meta::macro_expr(^^impl)]] decltype(auto) mem2(int) const;
  [[=std::meta::macro_expr(^^impl)]] friend decltype(auto) fr(S);
  static consteval auto raw(seq, seq) -> seq { return ^^{ 2 }; }
  int f() { return raw!() + S::raw!(); }
};
int g() { S s; return s.raw!(); }

// A class qualifier in the receiver form names a base of the class of the
// object.
consteval auto one(seq, seq) -> seq { return ^^{ 1 }; }
struct A { friend consteval auto one(seq, seq) -> seq; };
struct B { };
int h() { A a; return a.B::one!(); }
// The friends of A are not found through an unrelated class.
int i() { B b; return b.A::one!(); }

// expected-error-re@-21 {{expression macro 'decltype{{.}}auto{{.}} nodef{{.}}int{{.}}' must be declared '= defau}}
// expected-error-re@-21 {{expression macro 'decltype{{.}}auto{{.}} body{{.}}int{{.}}' cannot have a body}}
// expected-error-re@-19 {{expression macro 'decltype{{.}}auto{{.}} S::mem{{.}}int{{.}} const' is declared as a m}}
// expected-error-re@-19 {{expression macro 'decltype{{.}}auto{{.}} S::mem2{{.}}int{{.}} const' is declared as a}}
// expected-error-re@-19 {{annotation applied to non-defining friend declaration 'decltype{{.}}auto{{.}}}}
// expected-error-re@-18 {{'static consteval seq S::raw{{.}}seq, seq{{.}}' is a member function: macros a}}
// expected-error@-17 {{macro 'raw' has not been declared}}
// expected-error@-11 {{'B' is not a base of 'A'}}
// expected-error@-10 {{'A' is not a base of 'B'}}
// Round 3: S::raw!() means the friend macros of S, of which there are none.
// expected-error@-23 {{'S' has no friend macro named 'raw'}}
