// Converted from gcc/testsuite/g++.dg/token-injection/lexical-expr-macro-neg.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fproc-macro -Xclang -fmacro-lookup=lexical -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// PROJECT DESIGN (user decision 2026-12-02): with -fmacro-lookup=lexical
// expression macros and operator macros are not available.

#include <meta>

using seq = std::meta::token_sequence;

consteval seq impl(seq r, seq a) { return ^^{ 1 }; }

[[=std::meta::macro_expr(^^impl)]] decltype(auto) em(int) = default; // expected-error {{expression macros are not available with '-fmacro-lookup=lexical'}}
template <class T>
[[=std::meta::macro_expr(^^impl)]] decltype(auto) emt(T) = default; // expected-error {{expression macros are not available}}

struct V {
  int v;
  [[=std::meta::macro_expr(^^impl)]] friend decltype(auto) operator+(V, V) = default; // expected-error {{expression macros are not available}}
  [[=std::meta::macro_expr(^^impl)]] friend decltype(auto) get(const V&) = default; // expected-error {{expression macros are not available}}
};

// Without a raw-token macro of that name nothing is found: no
// argument-dependent lookup.
int f(V x) { return unknown!(x) + x.unknown!(); } // expected-error {{macro 'unknown' has not been declared}}
