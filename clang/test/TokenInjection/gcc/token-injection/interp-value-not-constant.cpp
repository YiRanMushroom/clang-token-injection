// Converted from gcc/testsuite/g++.dg/token-injection/interp-value-not-constant.C by dg2lit.py
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fsyntax-only -verify -verify-ignore-unexpected=note %s
// P3294R2 §4.2 — a token sequence expression is a constant expression only if its
// interpolated expressions are

#include <meta>

int n = 3;
constexpr auto t = ^^{ int x = \(n); };  // expected-note {{in 'constexpr' expansion}}
// expected-error@*:* {{'n' is not usable in a constant expression}}
