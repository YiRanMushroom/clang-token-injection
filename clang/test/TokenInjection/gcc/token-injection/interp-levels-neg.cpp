// Converted from gcc/testsuite/g++.dg/token-injection/interp-levels-neg.C by dg2lit.py
// XFAIL: *
// clang: needs raw-token macro calls name!(...) (T2-CALL).
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fproc-macro -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// Multi-level interpolation: errors.
#include <meta>
using seq = std::meta::token_sequence;

constexpr int v = 1;
// More levels than literals.
constexpr seq a = ^^{ \^(v) };		// expected-error {{this interpolator belongs to the literal 1 level outward, but only 0 literals enclose the one it is in}}
constexpr seq b = ^^{ ^^{ \^^(v) } };	// expected-error {{this interpolator belongs to the literal 2 levels outward, but only 1 literal encloses the one it is in}}
// expected-note@-2 {{each '^' after the backslash goes one literal outward}}

// The levels are counted where the tokens are finally parsed: this macro
// puts its argument into a literal of its own, and the generated function
// is where the argument's interpolator is parsed.
consteval seq make(seq, seq body) {
  return ^^{ consteval seq made() { return \(body); } };
}
make!(^^{ 1 + \^(v) })			// expected-error {{this interpolator belongs to the literal 1 level outward, but only 0 literals enclose the one it is in}}
// expected-note@-1 {{the tokens come from the expansion of macro 'make'}}

// A name that is not found in an outward interpolator: the hint.
consteval seq wrong() {
  return ^^{ ^^{ \^(nosuch) } };	// expected-error {{'nosuch' was not declared in this scope}}
  // expected-note@-1 {{if a name is not found, the tokens may have been put into a further token sequence literal}}
}
// dg2lit: was { dg-prune-output "in expansion of macro" }
