// Converted from gcc/testsuite/g++.dg/token-injection/lexical-two-phase.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fproc-macro -Xclang -fmacro-lookup=lexical -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// PROJECT DESIGN (user decision 2026-12-02): with -fmacro-lookup=lexical
// every macro call expands where it is written, also in a template whose
// receiver is type-dependent.  The expansion is template code, checked in
// two phases: what does not depend on a template parameter is diagnosed at
// the definition although the templates below are never instantiated.
// dg2lit: was { dg-prune-output "in expansion of macro" }

#include <meta>

using seq = std::meta::token_sequence;

consteval seq twice(seq r, seq) { return ^^{ ((\(r)).v * 2) }; }
consteval seq bad(seq r, seq) { return ^^{ ((\(r)).v + missing) }; } // expected-error {{'missing' was not declared}}
consteval seq ty(seq r, seq) { return ^^{ decltype(\(r))::type }; } // expected-error {{need 'typename'}}

// After the call: the rest of the block is not deferred.
template <class T> int f1(T t) { int r = t.twice!() + 1; return r + nope; } // expected-error {{'nope' was not declared}}
template <class T> int f2(T t) { int r = t.twice! + 1; return r + nope2; } // expected-error {{'nope2' was not declared}}
template <class T> int f3(T t) { { (void) t.twice!(); } return nope3; } // expected-error {{'nope3' was not declared}}

// In the expansion itself.
template <class T> int g1(T t) { return t.bad!(); }

// The price: the expansion is template code, so `typename` is needed
// where C++ requires it.
template <class T> int g2(T t) { t.ty!() x = 0; return x; } // expected-error {{'x' was not declared}}

// A macro has to be visible at the call, as any name.
template <class T> int h1(T t) { return t.later!(); } // expected-error {{macro 'later' has not been declared}}
consteval seq later(seq r, seq) { return ^^{ 0 }; }
