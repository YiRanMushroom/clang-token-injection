// Converted from gcc/testsuite/g++.dg/token-injection/macro-call-splice-neg.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fproc-macro -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// Round 3: errors of the new call forms.
// clang: Clang's wording ('[: M :]' is not a macro; undeclared names); the
// error in the deferred region is at an injected location.

#include <meta>
using seq = std::meta::token_sequence;

struct S { int v; };
int plain(int);
consteval seq one(seq, seq) { return ^^{ 1 }; }
struct Lib { friend consteval seq one(seq, seq); };

int a = [:^^S:]!();		// expected-error {{'[:^^S:]' is not a macro}}
int b = [:^^plain:]!(1);	// expected-error {{'[:^^plain:]' is not a macro}}
int c = Lib::two!();		// expected-error {{use of undeclared identifier 'two'}}
template <std::meta::info F> int f() { return [:F:]!(); }	// expected-error@*:* {{'[:F:]' is not a macro}}
int d = f<^^plain>();		// expected-note {{in instantiation of function template specialization}}
// dg2lit: was { dg-prune-output "a macro is" }
// expected-note@-3 {{in token sequence injected here}}
