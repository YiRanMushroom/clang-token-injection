// Converted from gcc/testsuite/g++.dg/token-injection/defer-block-neg.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fproc-macro -Wreturn-type -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// Deferred regions: what is diagnosed, and when.
#include <meta>
using seq = std::meta::token_sequence;

struct S { int v; };
consteval seq nothing(seq, seq) { return ^^{ }; }

// Code before the call is checked at the definition.
template <class T> int f1(T t) {
  int a = undeclared_before;	// expected-error {{not declared}}
  t.nothing!();
  return a;
}

// The deferred region is not checked at the definition...
template <class T> int f2(T t) {
  t.nothing!();
  return undeclared_after;
}

// ... but at the instantiation.
template <class T> int f3(T t) {
  t.nothing!();
  return undeclared_inst;	// expected-error {{not declared}}
}
int x3 = f3(S{1});

// A missing return is found at the instantiation.
template <class T> int f4(T t) {
  t.nothing!();
}				// expected-warning {{no return statement}}
int x4 = f4(S{1});

// A raw-token macro found by the instantiation only was not visible at the
// definition: say so.
template <class T> int f5(T t) {
  return t.later!();		// expected-error-re {{macro {{.}}later{{.}} was not declared at the point of definition of the template}}
}
consteval seq later(seq r, seq) { return ^^{ \(r).v }; }	// expected-note {{declared here}}
int x5 = f5(S{1});
// expected-note@-18 {{in token sequence injected here}}
// expected-note@-5 {{in token sequence injected here}}
