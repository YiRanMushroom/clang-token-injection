// Converted from gcc/testsuite/g++.dg/token-injection/friend-macro-neg.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fproc-macro -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// PROJECT DESIGN (user decisions 2026-12-02, 2026-12-04): a member macro is an error;
// an expression macro is declared `consteval name!(params) = impl;` and has no body.
// clang: Clang's wording (the member function by its name; undeclared names;
// unrelated class qualifiers).

#include <meta>

using seq = std::meta::token_sequence;

consteval auto impl(seq, seq) -> seq { return ^^{ 1 }; }

consteval nodef!(int);				// expected-error {{expected '= implementation'}}
consteval body!(int) { return 1; }		// expected-error {{expected '= implementation'}}

struct S {
  consteval mem!(int) const = impl;		// expected-error {{expected '= implementation'}}
  static consteval auto raw(seq, seq) -> seq { return ^^{ 2 }; }
  int f() { return raw!() + S::raw!(); }	// expected-error {{'raw' is a member function: macros are declared at namespace scope}}
  // expected-error@-1 {{'S' has no friend macro named 'raw'}}
};
int g() { S s; return s.raw!(); }		// expected-error {{use of undeclared identifier 'raw'}}

// A class qualifier in the receiver form names a base of the class of the
// object.
consteval auto one(seq, seq) -> seq { return ^^{ 1 }; }
struct A { friend consteval auto one(seq, seq) -> seq; };
struct B { };
int h() { A a; return a.B::one!(); }		// expected-error {{'B' is not a member of class 'A'}}
// The friends of A are not found through an unrelated class.
int i() { B b; return b.A::one!(); }		// expected-error {{'A' is not a member of class 'B'}}
