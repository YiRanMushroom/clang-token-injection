// RUN: %clang_cc1 -std=c++26 -freflection -fexperimental-new-constant-interpreter -fsyntax-only \
// RUN:   -Wno-unused-value -verify %s
//
// Ported from GCC g++.dg/reflect/init7.C (P4101 consteval-only values): the
// dg- directives are replaced by -verify expectations of Clang's diagnostics,
// which are on the lines of GCC's.



// Test that we properly detect using consteval-only variables without
// constexpr/constinit.

using info = decltype(^^int);

info r1 = ^^int; // expected-error {{'r1' is initialized with a consteval-only value but is not declared constexpr}} // expected-note {{a reflection is a consteval-only value}}
const info r2 = ^^int; // expected-error {{'r2' is initialized with a consteval-only value but is not declared constexpr}} // expected-note {{a reflection is a consteval-only value}}

constexpr info r3 = ^^int;
constinit info r4 = ^^int; // expected-error {{'r4' is initialized with a consteval-only value but is not declared constexpr}} // expected-note {{a reflection is a consteval-only value}}
const info *const p1 = &r3; // expected-error {{'p1' is initialized with a consteval-only value but is not declared constexpr}} // expected-note {{a pointer into the immediate object 'r3' is a consteval-only value}}
info *p2;
const info &q = r3; // expected-error {{'q' is initialized with a consteval-only value but is not declared constexpr}} // expected-note {{a reference to the immediate object 'r3' is a consteval-only value}}

void
g ()
{
  info l1 = ^^int; // expected-error {{'l1' is initialized with a consteval-only value but is not declared constexpr}}
  const info l2 = ^^int; // expected-error {{'l2' is initialized with a consteval-only value but is not declared constexpr}}
  constexpr info l3 = ^^int;
  static info l4 = ^^int; // expected-error {{'l4' is initialized with a consteval-only value but is not declared constexpr}} // expected-note {{a reflection is a consteval-only value}}
  static const info l5 = ^^int; // expected-error {{'l5' is initialized with a consteval-only value but is not declared constexpr}} // expected-note {{a reflection is a consteval-only value}}
  static constexpr info l6 = ^^int;
  static constinit info l7 = ^^int; // expected-error {{'l7' is initialized with a consteval-only value but is not declared constexpr}} // expected-note {{a reflection is a consteval-only value}}
}

consteval void
f ()
{
  info l1 = ^^int;
  const info l2 = ^^int;
  constexpr info l3 = ^^int;
  // Are these really OK?  Only if we don't call this function, I suppose.
  // See error8.C for that scenario.
  static info l4 = ^^int;
  static const info l5 = ^^int;
  static constexpr info l6 = ^^int;
  static constinit info l7 = ^^int;
}
