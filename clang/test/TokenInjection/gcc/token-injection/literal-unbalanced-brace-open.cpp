// Converted from gcc/testsuite/g++.dg/token-injection/literal-unbalanced-brace-open.C by dg2lit.py
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fsyntax-only -verify -verify-ignore-unexpected=note %s
// P3294R2 §4.1 — an unpaired opening brace inside a token sequence literal is an error

#include <meta>

// TODO(diag): the error may be reported here or at end of file.
constexpr auto t3 = ^^{ abc { def };  // expected-error {{}}

