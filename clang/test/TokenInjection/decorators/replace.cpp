// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -fdecorators -fexperimental-new-constant-interpreter -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -fdecorators -fexperimental-new-constant-interpreter -S -emit-llvm -o - %s | FileCheck %s --implicit-check-not=counted_too --implicit-check-not=_ZN1S1fEv '--implicit-check-not=call {{.*}}@_Z7countedv'
// expected-no-diagnostics

// std::meta::replace at namespace scope (T4-REPLACE slice (a)): the
// entity is discarded, its written body or initializer is not parsed,
// nothing of it is emitted, and the tokens are parsed in its place.

#include <meta>

using namespace std::meta;

// A variable: the replaced one is neither initialized nor emitted.
int initializations = 0;
int counted() { return ++initializations; }
consteval decorator_result to_long(info v) {
  return replace(^^{ long \(id(identifier_of(v))) = 1L << 40; });
}
@to_long int big = 0;
@to_long int big2 = counted();
static_assert(sizeof(big) == sizeof(long) && sizeof(big2) == sizeof(long));
// CHECK-DAG: @big = {{.*}}global i64 1099511627776
// CHECK-DAG: @big2 = {{.*}}global i64 1099511627776

// A constexpr variable and a variable template: the replaced one needs no
// initializer.
consteval decorator_result to_seven(info v) {
  return replace(^^{ constexpr int \(id(identifier_of(v))) = 7; });
}
@to_seven constexpr int seven = 1;
static_assert(seven == 7);
consteval decorator_result vt_long(info t) {
  return replace(^^{ template <class T> constexpr long \(id(identifier_of(t))) = sizeof(T) * 100; });
}
@vt_long template <class T> constexpr int vt = 1;
static_assert(vt<int> == 400);

// A function: the written body is not parsed, the new one is emitted.
consteval decorator_result stub(info f) {
  return replace(^^{ int \(id(identifier_of(f)))() { return 42; } });
}
@stub int broken() { this does not compile; }
// CHECK-DAG: define {{.*}}i32 @_Z6brokenv()
int use_broken() { return broken(); }

// The same signature: a new function, not a redefinition.
consteval decorator_result same(info f) {
  return replace(^^{ int \(id(identifier_of(f)))(int x) { return x + 1; } });
}
@same int inc(int x) { return x; }
static_assert(requires { inc(1); });
int use_inc() { return inc(1); }

// A function template decorated before its template-head.
consteval decorator_result two(info f) {
  return replace(^^{ template <class T, class U> T \(id(identifier_of(f)))(T a, U b) { return a + b; } });
}
@two template <class T> T add(T a) { return a; }
int use_add() { return add(1, 2.5); }

// A class: its member function bodies are not parsed; nothing of it is
// emitted.
consteval decorator_result empty(info c) {
  return replace(^^{ struct \(id(identifier_of(c))) { int kept = 3; }; });
}
@empty struct S {
  void f() { this would not compile; }
  static inline int counted_too = counted();
};
static_assert(S{}.kept == 3);

// An alias, in a namespace.
consteval decorator_result widen(info a) {
  return replace(^^{ using \(id(identifier_of(a))) = long; });
}
namespace ns { @widen using Count = int; }
static_assert(__is_same(ns::Count, long));

// Annotations of the old entity are transferred to the new one, without
// duplicates (milestones-r1: annotations are kept after replacement).
consteval decorator_result ann_rep(info c) {
  return replace(^^{ struct [[=2]] \(id(identifier_of(c))) { }; });
}
consteval decorator_result add_ann(info c) {
  annotate(c, reflect_constant(5));
  return keep();
}
@add_ann @ann_rep struct [[=1]] [[=2]] A { };
static_assert(annotations_of(^^A).size() == 3);

// Decorators written in the replacement run first, then the ones that had
// not run; the hooks queued before the replacement land on the new entity.
consteval void fin(info c) {
  queue_injection(^^{ constexpr int \(id(identifier_of(c), "_fields")) = \(reflect_constant((int) nonstatic_data_members_of(c, access_context::unchecked()).size())); });
}
consteval decorator_result hook(info) { return on_finalize(^^fin); }
consteval decorator_result rebuild(info c) {
  return replace(^^{ struct \(id(identifier_of(c))) { int a, b; }; });
}
consteval decorator_result add_c(info) { return add_members(^^{ int c; }); }
@hook @rebuild @add_c struct T { int x; };
static_assert(T_fields == 3);
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -Xclang -fdecorators -fexperimental-new-constant-interpreter -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -Xclang -fdecorators -fexperimental-new-constant-interpreter -S -emit-llvm -o - %s | FileCheck %s --implicit-check-not=counted_too --implicit-check-not=_ZN1S1fEv '--implicit-check-not=call {{.*}}@_Z7countedv'
