// RUN: %clang_cc1 -std=c++26 -freflection -fexperimental-new-constant-interpreter -emit-llvm -o /dev/null \
// RUN:   -Wno-unused-value -verify %s
//
// Ported from GCC g++.dg/reflect/init4.C (P4101 consteval-only values): the
// dg- directives are replaced by -verify expectations of Clang's diagnostics,
// which are on the lines of GCC's.
// constexpr variables pointing to an immediate function are valid (P4101R1,
// user decision 2026-12-04; GCC still rejects them, dg-bogus xfail).
// expected-no-diagnostics



// Test that we properly detect compounded consteval-only types.

using info = decltype(^^int);
constexpr static info glob = ^^::;
constexpr info array[3] = { glob, glob, glob };
consteval info foo () { return ^^::; }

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
constexpr H h{foo};

union U {
  int n;
  info i;
};
constexpr U u{.i = glob };

struct I {
  info i;
};
constexpr info I::*pmi = &I::i;
