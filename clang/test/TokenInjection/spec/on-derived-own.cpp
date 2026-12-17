// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -fsyntax-only -Xclang -verify %s
// expected-no-diagnostics
//
// Spec 9.4 (review [3.12], user 2026-12-14): a function that a base's
// on_derived runs on a derived class counts as one of that class's own
// decorators, so it may replace it (and discard), within 11.3.
#include <meta>
#include <type_traits>
using namespace std::meta;

consteval decorator_result swap(info d) {
  return replace(^^{ \(decl_of(d)) { int replaced = 1; }; });
}
consteval decorator_result root(info) { return on_derived(^^swap); }
@root struct Base { };
struct D : Base { int x; };
static_assert(D{}.replaced == 1 && !std::is_base_of_v<Base, D>);

// It still adds as before, and runs for every derived class.
consteval decorator_result reg(info) {
  return add_members(^^{ static constexpr bool registered = true; });
}
consteval decorator_result root2(info) { return on_derived(^^reg); }
@root2 struct B2 { };
struct E : B2 { };
struct F : E { };
static_assert(E::registered && F::registered);
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators -fsyntax-only -Xclang -verify %s
