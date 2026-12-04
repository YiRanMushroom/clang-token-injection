// Converted from gcc/testsuite/g++.dg/token-injection/add-base-access.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// clang: Clang's wording for access errors.
// add_base: the access of a base description (public, protected, private) is that of the base: is_public / is_protected / is_private of the base relationship, access checks of members and conversions as for a written base-specifier

#include <meta>
using namespace std::meta;

constexpr auto ctx = access_context::unchecked();

struct A { int a = 1; };
struct B { int b = 2; };
struct C { int c = 3; };

struct S {
  consteval {
    add_base(^^S, define_base(^^A));
    add_base(^^S, define_base(^^B, {.access = access_kind::protected_}));
    add_base(^^S, define_base(^^C, {.access = access_kind::private_}));
  }
  int sum() { return a + b + c; }	// all accessible inside
};

static_assert(is_public(bases_of(^^S, ctx)[0]));
static_assert(is_protected(bases_of(^^S, ctx)[1]));
static_assert(is_private(bases_of(^^S, ctx)[2]));
static_assert(bases_of(^^S, access_context::unprivileged()).size() == 1);
static_assert(!std::is_aggregate_v<S>);	// a non-public base

struct D : S {
  int f() { return a + b; }
  int g() { return c; }		// expected-error {{'c' is a private member of 'C'}}
};

void use(S &s) {
  A &ra = s;
  s.a = 0;
  s.b = 0;			// expected-error {{'b' is a protected member of 'B'}}
  s.c = 0;			// expected-error {{'c' is a private member of 'C'}}
  C &rc = s;			// expected-error {{cannot cast 'S' to its private base class 'C'}}
}

// A public non-virtual base keeps a C++17 aggregate an aggregate.
struct Agg {
  consteval { add_base(^^Agg, ^^A); }
  int x;
};
static_assert(std::is_aggregate_v<Agg>);
Agg ag{{7}, 8};
