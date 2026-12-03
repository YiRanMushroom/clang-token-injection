// Converted from gcc/testsuite/g++.dg/token-injection/decltype-macro-neg.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fproc-macro -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// A macro call that waits for the instantiation is printed as written.
#include <meta>
using seq = std::meta::token_sequence;
consteval seq getv(seq r, seq) { return ^^{ (\(r)).v }; }	// expected-error {{'struct B' has no member named 'v'}}
struct B { };
template <class T> auto f(T t) -> decltype(t.getv!());	// expected-note-re {{candidate 1: 'template<class T> decltype (t{{.}}getv!()) f(T)'}}
int x = f(B{});	// expected-error {{no matching function for call to 'f(B)'}}
// dg2lit: was { dg-prune-output "in expansion of macro" }
// dg2lit: was { dg-prune-output "In substitution of" }
// dg2lit: was { dg-prune-output "required from here" }
// dg2lit: was { dg-prune-output "there is 1 candidate" }
// dg2lit: was { dg-prune-output "substitution of deduced template arguments" }
