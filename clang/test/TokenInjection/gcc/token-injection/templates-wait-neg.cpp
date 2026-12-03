// Converted from gcc/testsuite/g++.dg/token-injection/templates-wait-neg.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fproc-macro -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// Macros in templates, round 3: a macro call in a template that does not
// depend on a template parameter is diagnosed at the instantiation, and not
// at all if the template is not instantiated.

#include <meta>
using seq = std::meta::token_sequence;

consteval seq bad1(seq, seq) { return ^^{ undeclared_1 }; } // expected-error {{'undeclared_1' was not declared}}
consteval seq bad2(seq, seq) { return ^^{ undeclared_2 }; } // expected-error {{'undeclared_2' was not declared}}

template <class T> int never() { return bad1!(); }
template <class T> int once() { return bad1!(); }	// expected-note {{in expansion of macro 'bad1'}}
int x = once<int>();					// expected-note {{required from here}}

// Out of a block: the call waits as one expression.
template <class T> struct D { int d = bad2!(); };	// expected-note {{in expansion of macro 'bad2'}}
D<int> dd;						// expected-note {{required from here}}
// expected-note@-6 {{in token sequence injected here}}
// dg2lit: was { dg-prune-output "In injected member" }
