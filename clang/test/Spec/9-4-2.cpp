// recon/spec/behavior.md 9.4, example 2: on_derived, returned by the decorator of a class, runs
// its function as a decorator on every class derived from it, once each.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify %s

#include <meta>
using namespace std::meta;

// Test scaffolding: how many members named `registered` a class declares itself (inherited ones
// do not count).
consteval int own(info c) {
  int n = 0;
  for (info m : members_of(c, access_context::unchecked()))
    if (has_identifier(m) && identifier_of(m) == "registered")
      ++n;
  return n;
}

consteval decorator_result reg(info derived) {
  return add_members(^^{ static constexpr bool registered = true; });
}
consteval decorator_result root(info) { return on_derived(^^reg); }

@root struct Base { };                     // reg does not run on Base itself
static_assert(own(^^Base) == 0);
struct D1 : Base { };                      // reg(^^D1) at the } of D1
static_assert(own(^^D1) == 1 && D1::registered);
struct D2 : D1 { };                        // reg(^^D2): indirectly derived counts
static_assert(own(^^D2) == 1 && D2::registered);
// The compiler warns about the base that cannot be reached; that is ordinary C++.
// expected-warning@+1 {{direct base 'Base' is inaccessible due to ambiguity}}
struct M2 : D1, Base { };                  // once, although Base is reached twice
static_assert(own(^^M2) == 1 && M2::registered);
template <class T> struct DT : D1 { };     // once for each specialization
static_assert(own(^^DT<int>) == 1 && DT<int>::registered);
static_assert(own(^^DT<char>) == 1 && DT<char>::registered);
