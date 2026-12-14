// recon/spec/behavior.md 12.2 (SPEC-FE-REVIEW-1213b) and recon/spec/archive/behavior-restrictive.md 3a.1 by default (P3294 8f502da): tokens a decorator after the
// head injects at an instantiation are looked up as those of a consteval block are (3a.1): unqualified names
// do not find members of a dependent base; this-> does.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

#include <meta>
using namespace std::meta;
template <class T> struct B { int base_v = 1; };
consteval decorator_result g(info) {
  return add_members(^^{
    int get() { return base_v; }
    int get2() { return this->base_v; }
  });
}
template <class T> @g struct D : B<T> { }; // expected-error {{explicit qualification required to use member 'base_v' from dependent base class}}
int x = D<int>{}.get2();
int y = D<int>{}.get();
static_assert(sizeof(D<int>) == sizeof(B<int>));
