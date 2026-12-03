// Converted from gcc/testsuite/g++.dg/token-injection/tokenize-no-preprocess-3.C by dg2lit.py
//
// Text made at compile time is only lexed: no diagnostics of the
// preprocessor (__VA_ARGS__ outside of a variadic macro), and what the
// lexer says is said where the text is made.
#include <meta>
static_assert(std::meta::tokenize("__VA_ARGS__ __LINE__ __VA_OPT__").size() == 3);
// clang: a failed precondition is the error of the constant expression (the
// initializer of the constexpr variable); the reason is a note.
// The lexer's complaint: a stray '"' (GCC: missing terminating " character).
constexpr auto bad = std::meta::tokenize("\"abc");	// expected-error {{must be initialized by a constant expression}} expected-note@*:* {{stray '"' in program}}
// dg2lit: was { dg-prune-output "in 'constexpr' expansion" }

// RUN lines at the end: the test depends on its line numbers
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fproc-macro -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
