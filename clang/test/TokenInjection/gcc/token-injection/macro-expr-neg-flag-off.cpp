// Converted from gcc/testsuite/g++.dg/token-injection/macro-expr-neg-flag-off.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// Project form (R6) — without -fproc-macro there are no expression or operator macro declarations: `consteval name!(...) = impl;` and `consteval operator@(...) = impl;` are not recognized (ordinary syntax errors), and there is no `!` call
// PROJECT DESIGN.  The impl is an ordinary consteval function and needs only
// -ftoken-injection.

#include <meta>

using seq = std::meta::token_sequence;

consteval auto twice_impl(seq, seq args) -> seq { return ^^{ (\(args)) * 2 }; }
consteval auto or_impl(seq, seq args) -> seq { return ^^{ true }; }

consteval twice!(int x) = twice_impl;			// expected-error {{'twice' does not name a type}}

struct Bool {
  bool b;
  friend consteval self!(this const Bool&) = twice_impl;	// expected-error {{'self' does not name a type}}
  friend consteval operator or(const Bool&, bool) = or_impl;	// expected-error-re {{{{(no type|pure specifier|initializer specified)}}}}
};
constexpr Bool x{true};

constexpr int a = twice!(1);				// expected-error {{'twice' was not declared}}
constexpr int b = x.self!();				// expected-error {{no member named 'self'}}
constexpr bool d = x or false;				// expected-error {{used before its definition}}

// dg2lit: was { dg-prune-output "expected" }
// dg2lit: was { dg-prune-output "used but never defined" }
