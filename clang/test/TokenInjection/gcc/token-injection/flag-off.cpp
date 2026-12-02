// Converted from gcc/testsuite/g++.dg/token-injection/flag-off.C by dg2lit.py
// RUN: %clang_cc1 -std=c++26 -freflection -fsyntax-only -verify -verify-ignore-unexpected=note %s
// plan §3.1 — without -ftoken-injection, `^^{` is not a token sequence literal

#include <meta>

constexpr auto t = ^^{ a + b };  // expected-error {{}}
