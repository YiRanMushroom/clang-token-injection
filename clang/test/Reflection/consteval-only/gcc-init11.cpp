// RUN: %clang_cc1 -std=c++26 -freflection -fexperimental-new-constant-interpreter -fsyntax-only \
// RUN:   -Wno-unused-value -verify %s
//
// Ported from GCC g++.dg/reflect/init11.C (P4101 consteval-only values): the
// dg- directives are replaced by -verify expectations of Clang's diagnostics,
// which are on the lines of GCC's.




using info = decltype(^^void);

struct A {
  info i;
  constexpr A() : i{^^void} {} // expected-error {{consteval-only value outside an immediate function context}}
};

struct B {
  info i;
  B() : i{^^void} {} // expected-error {{consteval-only value outside an immediate function context}}
};

struct C {
  info i;
  constexpr C() : i{} {}
};

struct D {
  info i;
  D() : i{} {}
};
