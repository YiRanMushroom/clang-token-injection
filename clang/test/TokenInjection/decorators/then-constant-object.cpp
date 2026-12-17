// Spec 9 table, then(d) (decided by main 2026-12-16): d is a reflection of
// anything that may follow '@': a function, a constexpr object, or a
// constant object such as reflect_constant(obj) or of a lambda; an object is
// called through its operator(). Both modes.
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -fsyntax-only -Xclang -verify %s
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -fexperimental-macro-support -fsyntax-only -Xclang -verify %s
// expected-no-diagnostics
#include <meta>
using namespace std::meta;
struct Mk {
  int k;
  consteval decorator_result operator()(info) const {
    return add_members(^^{ static constexpr int k = \(reflect_constant(k)); });
  }
};
constexpr Mk three{3};
consteval decorator_result withvar(info) { return then(^^three); }
consteval decorator_result withobj(info) { return then(reflect_constant(Mk{4})); }
consteval decorator_result withlambda(info) {
  return then(reflect_constant([](info) consteval -> decorator_result {
    return add_members(^^{ int l; });
  }));
}
@withvar struct A { };
static_assert(A::k == 3);
@withobj struct B { };
static_assert(B::k == 4);
@withlambda struct C { };
int c = C{}.l;
