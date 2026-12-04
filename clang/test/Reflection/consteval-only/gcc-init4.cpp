// RUN: %clang_cc1 -std=c++26 -freflection -fexperimental-new-constant-interpreter -fsyntax-only \
// RUN:   -Wno-unused-value -verify %s
//
// Ported from GCC g++.dg/reflect/init4.C (P4101 consteval-only values): the
// dg- directives are replaced by -verify expectations of Clang's diagnostics,
// which are on the lines of GCC's.
// constexpr variables pointing to an immediate function: P4101R1 calls them
// valid, GCC rejects them (dg-bogus xfail) and so does Clang (R11-VAR).



// Test that we properly detect compounded consteval-only types.

using info = decltype(^^int);
constexpr static info glob = ^^::;
constexpr info array[3] = { glob, glob, glob };
consteval info foo () { return ^^::; } // expected-note {{declared here}}

struct A {
  info i = ^^int;
};
constexpr A a;

struct B {
  A a;
};
constexpr B b;

struct C {
  const info *i = &glob;
};
constexpr C c;

struct D {
  int i;
  C c;
  consteval D() : c{}, i{42} { }
};
constexpr D d;

struct E {
  info arr[2];
  consteval E() : arr{glob, glob} { }
};
constexpr E e;

struct F {
  const info &r;
  consteval F() : r{glob} { }
};
constexpr F f;

struct G {
  B b;
};
constexpr G g;

struct H {
  info (*fp)();
};
constexpr H h{foo}; // expected-error {{constexpr variable 'h' must be initialized by a constant expression}} // expected-note {{pointer to a consteval declaration is not a constant expression}}

union U {
  int n;
  info i;
};
constexpr U u{.i = glob };

struct I {
  info i;
};
constexpr info I::*pmi = &I::i;
