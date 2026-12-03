// Converted from gcc/testsuite/g++.dg/token-injection/interp-pack-neg.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// P4380R1 §2 — ill-formed pack interpolations: `...` with no pack, an unexpanded pack, a separator that is not interpolable
// The paper gives the two valid forms only; the errors follow the ordinary
// rules for pack expansions.

#include <meta>

// `...` inside an interpolation needs a pack in the pattern.
consteval auto no_pack(int x) {
  return ^^{ \(x...) };              // expected-error {{}}
}

// A pack in an interpolation must be expanded there: the `...` after the
// interpolation is only a token.
template <int... Is>
consteval auto unexpanded() {
  return ^^{ \(Is)... };             // expected-error {{}}
}

// The separator form needs the `...`.
template <int... Is>
consteval auto sep_without_pack() {
  return ^^{ \(1; ^^{ + }) };        // expected-error {{}}
}

// The separator is an expression and is parsed where the literal is written.
template <int... Is>
consteval auto bad_sep() {
  return ^^{ \(Is...; undeclared_separator) };   // expected-error {{}}
}

// Nothing may follow the separator.
template <int... Is>
consteval auto two_seps() {
  return ^^{ \(Is...; ^^{ + }; ^^{ - }) };       // expected-error {{}}
}
