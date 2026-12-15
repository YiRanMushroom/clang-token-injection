// recon/spec/behavior.md 12.5, example 3: partial specializations and decorators may be combined (review
// [3.11], user 2026-12-14). The primary's decorators for each specialization run only for those made from
// it; a decorator on a partial specialization that takes an info receives std::meta::info{} for now.
// expected-no-diagnostics

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

#include <meta>
using namespace std::meta;

consteval decorator_result d(info) { return add_members(^^{ static constexpr bool has_d = true; }); }
template <class X> concept HasD = requires { X::has_d; };

template <class T> @d struct P { };
template <class T> struct P<T*> { };         // OK
static_assert(HasD<P<int>>);                 // d ran on P<int>
static_assert(!HasD<P<int*>>);               // d did not run: P<int*> is made from P<T*>

consteval decorator_result e(info r) {
  if (r != info{}) throw 1;
  return define_outside(^^{ constexpr bool e_ran = true; });
}
template <class T> struct Q { };
template <class T> @e struct Q<T*> { };      // OK: e receives std::meta::info{} for now
static_assert(e_ran);
