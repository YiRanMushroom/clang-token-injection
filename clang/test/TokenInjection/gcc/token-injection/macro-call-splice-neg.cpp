// Converted from gcc/testsuite/g++.dg/token-injection/macro-call-splice-neg.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fproc-macro -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// Round 3: errors of the new call forms.

#include <meta>
using seq = std::meta::token_sequence;

struct S { int v; };
int plain(int);
consteval seq one(seq, seq) { return ^^{ 1 }; }
struct Lib { friend consteval seq one(seq, seq); };

int a = [:^^S:]!();		// expected-error {{does not designate a macro}}
int b = [:^^plain:]!(1);	// expected-error {{does not designate a macro}}
int c = Lib::two!();		// expected-error {{'Lib' has no friend macro named 'two'}}
template <std::meta::info F> int f() { return [:F:]!(); }	// expected-error {{does not designate a macro}}
int d = f<^^plain>();		// expected-note {{required from here}}
// dg2lit: was { dg-prune-output "a macro is" }
// expected-note@-3 {{in token sequence injected here}}
