// recon/spec/behavior.md 8.1, example 1: several decorators run in the order written, and each
// sees what the ones before it did.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify %s

// expected-no-diagnostics
#include <meta>
using namespace std::meta;

consteval decorator_result add_x(info c) { return add_members(^^{ int x; }); }
consteval decorator_result count(info c) {
  int n = nonstatic_data_members_of(c, access_context::unchecked()).size();
  return add_members(^^{ static constexpr int n = \(reflect_constant(n)); });
}

@add_x @count struct A { };          // A::n == 1: count sees the x that add_x added
@count @add_x struct B { };          // B::n == 0: count ran first

static_assert(A::n == 1);
static_assert(B::n == 0);
static_assert(type_of(^^A::x) == (^^int) && type_of(^^B::x) == (^^int));
