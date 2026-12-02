// Converted from gcc/testsuite/g++.dg/token-injection/report-tokens-non-sequence.C by dg2lit.py
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fsyntax-only -verify -verify-ignore-unexpected=note %s
// P3294R2 §4.6 — __report_tokens requires a token sequence

#include <meta>

consteval {
  __report_tokens(^^int);   // expected-error {{}}
}

consteval {
  __report_tokens(42);      // expected-error {{}}
}
