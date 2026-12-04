// Converted from gcc/testsuite/g++.dg/decorators/chain-replace.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// @a @b decl: the decorators run in the order written (a, then b).  constify
// replaces the class (std::meta::replace) with one whose data members are
// const; a decorator that has not run yet runs on the new class, what the
// earlier ones did is in the class constify sees.

#include <meta>
#include <type_traits>

using namespace std::meta;

// Adds a member `extra`.
consteval decorator_result add_extra(info) {
  return add_members(^^{ int extra {}; });
}
// The class again, with every data member const.
consteval decorator_result constify(info cls) {
  token_sequence ts;
  for (info m : nonstatic_data_members_of(cls, access_context::unchecked()))
    ts += ^^{ const \(type_of(m)) \id(identifier_of(m)) {}; };
  return replace(^^{ struct \id(identifier_of(cls)) { \tokens(ts) }; });
}
// Records how many data members it saw.
consteval decorator_result count(info cls) {
  auto n = nonstatic_data_members_of(cls, access_context::unchecked()).size();
  return add_members(^^{ static constexpr int seen = \(std::meta::reflect_constant(n)); });
}

// Order matters: the decorator written first runs first.
@add_extra @constify struct A { int v; };      // extra is added, then everything is made const
@constify @add_extra struct B { int v; };      // v is made const, then a non-const extra is added
@add_extra @count struct D { int v; };
@add_extra @constify @count struct E { int v; };
static_assert(std::is_same_v<decltype(A::v), const int> and std::is_same_v<decltype(A::extra), const int>);
static_assert(std::is_same_v<decltype(B::v), const int> and std::is_same_v<decltype(B::extra), int>);
static_assert(D::seen == 2);
static_assert(E::seen == 2 and std::is_same_v<decltype(E::extra), const int>);
