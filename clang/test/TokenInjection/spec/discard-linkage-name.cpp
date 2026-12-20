// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -S -emit-llvm -o - %s | FileCheck %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -std=c++26 -freflection -ftoken-injection -fdecorators -emit-llvm -o - %s | FileCheck %s --check-prefix=MSVC

// A discarded entity and the entity that later takes its name are two
// entities: their linkage names differ. The discarded one carries a tag made
// from its declaration, the same in every translation unit.

#include <meta>
using namespace std::meta;

// linkage_name_of needs the standard library, which the Microsoft ABI run
// does not have.
#if __has_include(<string_view>)
#define DIFFERENT_NAMES(a, b) static_assert(linkage_name_of(a) != linkage_name_of(b))
#else
#define DIFFERENT_NAMES(a, b) static_assert(a != b)
#endif

consteval decorator_result alias_old(info c) {
  return define_outside(^^{ using Old = \(c); }).with_next(discard());
}
@alias_old struct B { int v = 1; };
struct B { long w = 2; };

static_assert(dealias(^^Old) != ^^B);
DIFFERENT_NAMES(dealias(^^Old), ^^B);

// CHECK-DAG: define {{.*}} @_Z1f1BB19dis{{[0-9a-f]+}}(
// CHECK-DAG: define {{.*}} @_Z1f1B(
// MSVC-DAG: define {{.*}} @"?f@@YAHUB@[abi:dis{{[0-9a-f]+}}]@@@Z"
// MSVC-DAG: define {{.*}} @"?f@@YAHUB@@@Z"
int f(Old o) { return o.v; }
int f(B b) { return (int)b.w; }

// Two entities discarded with the same declaration are different too.
consteval decorator_result keep_first(info c) {
  return define_outside(^^{ using First = \(c); }).with_next(discard());
}
consteval decorator_result keep_second(info c) {
  return define_outside(^^{ using Second = \(c); }).with_next(discard());
}
@keep_first struct E { };
@keep_second struct E { };
struct E { };
DIFFERENT_NAMES(dealias(^^First), dealias(^^Second));
DIFFERENT_NAMES(dealias(^^Second), ^^E);

// A discarded function keeps its definition under its own name.
consteval decorator_result keep_function(info c) {
  return define_outside(^^{ inline int (*const old_g)() = \(c); })
      .with_next(discard());
}
// CHECK-DAG: define {{.*}} @_Z1gB19dis{{[0-9a-f]+}}v(
// CHECK-DAG: define {{.*}} @_Z1gv(
// MSVC-DAG: define {{.*}} @"?g@[abi:dis{{[0-9a-f]+}}]@@YAHXZ"
// MSVC-DAG: define {{.*}} @"?g@@YAHXZ"
@keep_function int g() { return 1; }
int g() { return 2; }
int use() { return old_g() + g(); }

// The declaration that replace() throws away is a different entity from its
// replacement, also when it is still reached through a reflection.
consteval decorator_result keep_replaced(info c) {
  return define_outside(^^{ using OldR = \(c); })
      .with_next(replace(^^{ struct R { long w = 2; }; }));
}
@keep_replaced struct R { int v = 1; };
static_assert(dealias(^^OldR) != ^^R);
DIFFERENT_NAMES(dealias(^^OldR), ^^R);
// CHECK-DAG: define {{.*}} @_Z1h1RB19dis{{[0-9a-f]+}}(
// CHECK-DAG: define {{.*}} @_Z1h1R(
int h(OldR o) { return o.v; }
int h(R r) { return (int)r.w; }

// A discarded class template: its specializations carry the tag.
consteval decorator_result keep_template(info c) {
  return define_outside(^^{ template <class T> using OldT = \(c)<T>; })
      .with_next(discard());
}
@keep_template template <class T> struct T1 { T v; };
template <class T> struct T1 { T w; };
// CHECK-DAG: define {{.*}} @_Z1t2T1B19dis{{[0-9a-f]+}}IiE(
// CHECK-DAG: define {{.*}} @_Z1t2T1IiE(
int t(OldT<int> o) { return o.v; }
int t(T1<int> n) { return n.w; }
