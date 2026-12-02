// Converted from gcc/testsuite/g++.dg/decorators/chain-remove.C by dg2lit.py
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fmetaclass -fsyntax-only -verify -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// @a @b decl: the decorator nearest the declaration runs first, on the
// open class, and the next one sees what it did (ported from the prototype
// model: constify replaces the data members with remove + add_members).

#include <meta>
#include <type_traits>

using namespace std::meta;

// Adds a member `extra`.
consteval decorator_result add_extra(info) {
  return add_members(^^{ int extra {}; });
}
// Makes every data member const.
consteval decorator_result constify(info cls) {
  token_sequence ts;
  for (info m : nonstatic_data_members_of(cls, access_context::unchecked())) {
    remove(m);
    ts += ^^{ const \(type_of(m)) \id(identifier_of(m)) {}; };
  }
  return add_members(ts);
}
// Records how many data members it saw.
consteval decorator_result count(info cls) {
  auto n = nonstatic_data_members_of(cls, access_context::unchecked()).size();
  return add_members(^^{ static constexpr int seen = \(n); });
}

// Order matters: the lower decorator runs first.
@constify @add_extra struct A { int v; };      // extra is added, then everything is made const
@add_extra @constify struct B { int v; };      // v is made const, then a non-const extra is added
@count @add_extra struct D { int v; };
static_assert(std::is_same_v<decltype(A::v), const int> and std::is_same_v<decltype(A::extra), const int>);
static_assert(std::is_same_v<decltype(B::v), const int> and std::is_same_v<decltype(B::extra), int>);
static_assert(D::seen == 2);
