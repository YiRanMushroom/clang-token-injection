// Converted from gcc/testsuite/g++.dg/token-injection/literal-unbalanced-brace-close.C by dg2lit.py
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fsyntax-only -verify -verify-ignore-unexpected=note %s
// P3294R2 §4.1 — the literal ends at the first unmatched closing brace; what follows is ordinary code

#include <meta>

constexpr auto t = ^^{ abc } def };  // expected-error {{}}
// clang: the stray closing brace is a second error.
// expected-error@-2 {{extraneous closing brace}}
