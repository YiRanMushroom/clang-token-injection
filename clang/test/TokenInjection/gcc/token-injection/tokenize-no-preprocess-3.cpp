// Converted from gcc/testsuite/g++.dg/token-injection/tokenize-no-preprocess-3.C by dg2lit.py
//
// Text made at compile time is only lexed: no diagnostics of the
// preprocessor (__VA_ARGS__ outside of a variadic macro), and what the
// lexer says is said where the text is made.
#include <meta>
static_assert(std::meta::tokenize("__VA_ARGS__ __LINE__ __VA_OPT__").size() == 3);
constexpr auto bad = std::meta::tokenize("\"abc");	// expected-error {{missing terminating " character}}
// dg2lit: was { dg-prune-output "in 'constexpr' expansion" }

// RUN lines at the end: the test depends on its line numbers
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fproc-macro -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
