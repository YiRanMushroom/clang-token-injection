// Converted from gcc/testsuite/g++.dg/token-injection/operator-template-reparse-2.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fproc-macro -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// Two-phase checking of a template that has operator expressions which
// may select an operator macro is as usual.
#include <meta>
using seq = std::meta::token_sequence;
struct W { int v; };
consteval seq inc_impl(seq r, seq) { return ^^{ \(r).v + 1 }; }
consteval operator++(W, int) = inc_impl;
template <class T> int g1(T a) { return a++ * undeclared_name; }	// expected-error {{undeclared identifier}} clang: GCC "not declared"
// At the instantiation, the errors of the parse are reported once.
template <class T> int g3(T a) { return a++ * nullptr; }	// expected-error {{invalid operands}}
int x3 = g3(W{1});	// expected-note {{in instantiation of}} clang: GCC "required from here"
// dg2lit: was { dg-prune-output "in token sequence injected here" }
