// Converted from gcc/testsuite/g++.dg/token-injection/interp-value-not-constant.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// P3294R2 §4.2 — a token sequence expression is a constant expression only if its
// interpolated expressions are

#include <meta>

int n = 3;
// clang: a failed precondition is the error of the constant expression (the
// initializer of the constexpr variable); the reason is a note.
constexpr auto t = ^^{ int x = \(std::meta::reflect_constant(n)); };  // expected-error {{must be initialized by a constant expression}} expected-note@*:* {{read of non-const variable 'n'}}
