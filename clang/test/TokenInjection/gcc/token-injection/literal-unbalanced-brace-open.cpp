// Converted from gcc/testsuite/g++.dg/token-injection/literal-unbalanced-brace-open.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// P3294R2 §4.1 — an unpaired opening brace inside a token sequence literal is an error

#include <meta>

// TODO(diag): the error may be reported here or at end of file.
constexpr auto t3 = ^^{ abc { def };  // expected-error {{}}
// clang: the declaration has no ';' either (GCC: expected ',' or ';' at end of input).
// expected-error@-2 {{expected ';' after top level declarator}}

