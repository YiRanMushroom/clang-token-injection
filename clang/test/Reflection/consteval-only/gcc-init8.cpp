// RUN: %clang_cc1 -std=c++26 -freflection -fexperimental-new-constant-interpreter -emit-llvm -o /dev/null \
// RUN:   -Wno-unused-value -verify %s
//
// Ported from GCC g++.dg/reflect/init8.C (P4101 consteval-only values): the
// dg- directives are replaced by -verify expectations of Clang's diagnostics,
// which are on the lines of GCC's.
// expected-no-diagnostics



// Test member list initializers.

using info = decltype(^^int);

struct A {
  info i;
  consteval A() : i{^^void} {}
};

static_assert (A{}.i == ^^void);
constexpr A a;
static_assert (a.i == ^^void);
constexpr A a2;
static_assert (a2.i == ^^void);
