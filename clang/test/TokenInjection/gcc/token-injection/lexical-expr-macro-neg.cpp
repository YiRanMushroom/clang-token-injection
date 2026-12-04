// Converted from gcc/testsuite/g++.dg/token-injection/lexical-expr-macro-neg.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fproc-macro -Xclang -fmacro-lookup=lexical -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// PROJECT DESIGN (user decision 2026-12-02): with -fmacro-lookup=lexical
// expression macros and operator macros are not available.

#include <meta>

using seq = std::meta::token_sequence;

consteval seq impl(seq r, seq a) { return ^^{ 1 }; }

consteval em!(int) = impl; // expected-error {{expression macros are not available with '-fmacro-lookup=lexical'}}
template <class T>
consteval emt!(T) = impl; // expected-error {{expression macros are not available}}

struct V {
  int v;
  friend consteval operator+(V, V) = impl; // expected-error {{expression macros are not available}}
  friend consteval get!(const V&) = impl; // expected-error {{expression macros are not available}}
};

// Without a raw-token macro of that name nothing is found: no
// argument-dependent lookup.
int f(V x) { return unknown!(x) + x.unknown!(); } // expected-error {{macro 'unknown' has not been declared}}
