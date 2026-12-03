// Converted from gcc/testsuite/g++.dg/token-injection/report-tokens-non-sequence.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// P3294R2 §4.6 — __report_tokens requires a token sequence

#include <meta>

// clang: the error is the consteval block's, the reason a note.
consteval { // expected-error {{could not evaluate consteval block}}
  __report_tokens(^^int);   // expected-note@*:* {{expected a token sequence, but got a type}}
}

// clang: the block, whose body is invalid, is an error too.
consteval { // expected-error {{could not evaluate consteval block}}
  __report_tokens(42);      // expected-error {{}}
}
