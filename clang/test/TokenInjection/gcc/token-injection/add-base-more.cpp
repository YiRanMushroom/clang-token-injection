// Converted from gcc/testsuite/g++.dg/token-injection/add-base-more.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection %s -o %t
// RUN: %t
// add_base: more cases.  Annotations of written bases survive an addition; an empty added base is laid out as an empty base; a nested class adds a base to the enclosing class while both are open; a local class; a repeated base gets the usual warning; using-declarations of members (and overloads) of an added private base

#include <meta>
using namespace std::meta;
constexpr auto ctx = access_context::unchecked();

struct A { int a = 1; };
struct E { };
struct Tag { int v; };

// Annotated written base keeps its annotation after an addition.
struct S : [[=Tag{5}]] A {
  consteval { add_base(^^S, ^^E); }
  int x;
};
static_assert(annotations_of(bases_of(^^S, ctx)[0]).size() == 1);
static_assert(annotations_of(bases_of(^^S, ctx)[1]).size() == 0);
static_assert(sizeof(S) == 2 * sizeof(int));	// empty base optimization

// A nested class adds a base to the enclosing class.
struct Outer {
  struct Inner {
    consteval { add_base(^^Outer, ^^A); }
  };
  int g() { return a; }
};
static_assert(std::is_base_of_v<A, Outer>);

// Repeated base: warning at completion as for a written one.
struct D1 : A { };
// clang: reported where add_base was called, in Clang's wording.
struct R : D1 {
  consteval { add_base(^^R, ^^A); }	// expected-warning {{direct base 'A' is inaccessible due to ambiguity}}
};

int f() {
  struct Local {
    consteval { add_base(^^Local, ^^A); }
    int h() { return a; }
  };
  return Local().h();
}

// Using-declarations of base members after the addition.
struct B2 { int m(int) { return 1; } int m(double) { return 2; } };
struct U {
  consteval { add_base(^^U, define_base(^^B2, {.access = access_kind::private_})); }
public:
  using B2::m;
  int m(char) { return 3; }
};

int main() {
  U u;
  if (u.m(1) != 1 || u.m(1.0) != 2 || u.m('c') != 3 || f() != 1)
    __builtin_abort();
  Outer o;
  if (o.g() != 1)
    __builtin_abort();
}
