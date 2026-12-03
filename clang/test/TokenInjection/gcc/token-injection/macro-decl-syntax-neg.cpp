// Converted from gcc/testsuite/g++.dg/token-injection/macro-decl-syntax-neg.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fproc-macro -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// Round 3: errors of the declaration syntax of expression macros.

#include <meta>
using seq = std::meta::token_sequence;
consteval seq one_impl(seq, seq) { return ^^{ 1 }; }
struct S { int v; };

consteval recv!(this const S& s) = one_impl;
consteval plain!(int) = one_impl;
int a = recv!(S{1});		// expected-error-re {{declared with 'this'; they are called as 'obj{{.}}recv!}}
int b = S{1}.plain!();		// expected-error-re {{{{(macro 'plain' has not been declared|declared without 'this')}}}}

// An overloaded macro name has no single reflection.
consteval ovl!(int) = one_impl;
consteval ovl!(double) = one_impl;
constexpr auto r = ^^ovl;	// expected-error {{names more than one declaration of an expression macro}}

void g() {
  consteval local!(int) = one_impl;	// expected-error {{declared at namespace or class scope}}
}
consteval noimpl!(int);		// expected-error {{expected '= implementation'}}
// dg2lit: was { dg-prune-output "declaration does not declare anything" }
