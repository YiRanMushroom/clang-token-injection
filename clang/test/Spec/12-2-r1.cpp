// recon/spec/behavior.md 12.2 (SPEC-FE-REVIEW-1213b): tokens a decorator after the head injects at an
// instantiation find members of a dependent base unqualified, as those of a consteval block do (2.4).
// expected-no-diagnostics

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

#include <meta>
using namespace std::meta;
// 12.2: tokens a decorator injects at an instantiation find members of a dependent base.
template <class T> struct B { int base_v = 1; };
consteval decorator_result g(info) { return add_members(^^{ int get() { return base_v; } }); }
template <class T> @g struct D : B<T> { };
int x = D<int>{}.get();
static_assert(sizeof(D<int>) == sizeof(B<int>));
