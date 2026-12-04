// RUN: %clang_cc1 -std=c++26 -freflection -fexperimental-new-constant-interpreter -fsyntax-only \
// RUN:   -Wno-unused-value -verify %s
//
// Ported from GCC g++.dg/reflect/init10.C (P4101 consteval-only values): the
// dg- directives are replaced by -verify expectations of Clang's diagnostics,
// which are on the lines of GCC's.



// Test member list initializers.

using info = decltype(^^int);

struct A {
  info i;
  consteval A() : i{^^void} {}
};

A a1; // expected-error {{'a1' is initialized with a consteval-only value but is not declared constexpr}} // expected-note {{a reflection is a consteval-only value (subobject i)}}
constinit A a2; // expected-error {{'a2' is initialized with a consteval-only value but is not declared constexpr}} // expected-note {{a reflection is a consteval-only value (subobject i)}}
constexpr A a3;

struct B {
 info i;
 info j;
 consteval B() : i{}, j{i} {}
};

B b1;
constinit B b2;
constexpr B b3;
