// Converted from gcc/testsuite/g++.dg/token-injection/interp-outside-literal.C by dg2lit.py
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fsyntax-only -verify -verify-ignore-unexpected=note %s
// P3294R2 §4.2 — interpolators exist only inside a token sequence literal

#include <meta>

constexpr int x = 1;
constexpr int y = \(x);                           // expected-error {{}}
constexpr std::meta::info z = \tokens(^^{ a });   // expected-error {{}}
