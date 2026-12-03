// Converted from gcc/testsuite/g++.dg/token-injection/templates-lookup-neg.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fproc-macro -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// Macros in templates, round 3: lookup in a deferred region as of the
// definition.  A raw-token macro declared after the template is not seen
// (and is diagnosed as such); an ordinary function declared after it is
// not seen either.

#include <meta>
using seq = std::meta::token_sequence;
consteval seq id(seq, seq a) { return ^^{ (\(a)) }; }

template <class T> int f1() { return later!(); }	// expected-error {{macro 'later' was not declared at the point of definition of the template}}
consteval seq later(seq, seq) { return ^^{ 1 }; }	// expected-note {{declared here, after the template}}
int x1 = f1<int>();

template <class T> int f2() { return id!(h()); }	// expected-error {{'h' was not declared in this scope}}
int h() { return 2; }
int x2 = f2<int>();
// expected-note@-7 {{in token sequence injected here}}
// expected-note@-4 {{in expansion of macro 'id'}}
// expected-note@-5 {{in token sequence injected here}}
// expected-error-re@-6 {{there are no arguments to {{.}}h{{.}} that depend on a template parameter}}
