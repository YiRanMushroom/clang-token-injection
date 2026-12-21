// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -fsyntax-only -Xclang -verify %s

// Members for a variadic class template. A consteval block of the template
// runs at its definition, so what it injects is template code and names the
// pack. Members a decorator adds to each specialization are parsed with the
// template parameters bound to the arguments; naming a pack there is not
// implemented yet.
#include <meta>
using namespace std::meta;

template <class... Ts> struct B {
  consteval { queue_injection(^^{ static constexpr int m = (int(sizeof(Ts)) + ... + 0); }); }
};
static_assert(B<int, char>::m == 5 && B<>::m == 0);

consteval decorator_result add_size(info) {
  return add_members(^^{ static constexpr int f() { return (int(sizeof(Ts)) + ... + 0); } }); // expected-error {{naming the template parameter pack 'Ts' in members added to a specialization is not implemented yet}}
}
template <class... Ts> @add_size struct C {};
C<int, int> c;                                // expected-note {{in instantiation of}}

// A member that is not named like the pack.
consteval decorator_result add_count(info) {
  return add_members(^^{ static constexpr int count = 2; });
}
template <class... Ts> @add_count struct D {};
static_assert(D<int>::count == 2);
