// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -std=c++26 -freflection -ftoken-injection -emit-llvm -fexperimental-new-constant-interpreter -o - %s | FileCheck %s
// RUN: %clang_cc1 -triple x86_64-linux-gnu -std=c++26 -freflection -ftoken-injection -emit-llvm -fexperimental-new-constant-interpreter -o - %s | FileCheck %s --check-prefix=ITANIUM
// Microsoft ABI names (behavior.md 15.2 and reflections as template arguments):
// std::meta::info is mangled as Clang's other own builtin types, a reflection
// constant as 'R' and its Itanium mangling, and the content tag of an added
// member as a scope of its own, [abi:inj<hash>].

#include <meta>

namespace n {
struct A {};
int v;
template <class T> struct TT {};
enum E { e1 };
} // namespace n

template <std::meta::info R> int f() { return 0; }
template <class T> int g() { return 0; }

struct WithInfo {
  std::meta::info r;
};
template <WithInfo W> int h() { return 0; }

// CHECK-DAG: define {{.*}} @"??$g@U__meta_info@__clang@@@@YAHXZ"
// CHECK-DAG: define {{.*}} @"??$f@$RLDmtyN1n1AEE@@@YAHXZ"
// CHECK-DAG: define {{.*}} @"??$f@$RLDmtyiE@@@YAHXZ"
// CHECK-DAG: define {{.*}} @"??$f@$RLDmvrN1n1vEE@@@YAHXZ"
// CHECK-DAG: define {{.*}} @"??$f@$RLDmnuE@@@YAHXZ"
// CHECK-DAG: define {{.*}} @"??$f@$RLDmgsE@@@YAHXZ"
// CHECK-DAG: define {{.*}} @"??$f@$RLDmns1nE@@@YAHXZ"
// CHECK-DAG: define {{.*}} @"??$f@$RLDmct1n2TTE@@@YAHXZ"
// CHECK-DAG: define {{.*}} @"??$f@$RLDmen1n1E2e1E@@@YAHXZ"
// CHECK-DAG: define {{.*}} @"??$h@$2UWithInfo@@U__meta_info@__clang@@RLDmtyiE@@@@YAHXZ"
// A std::nullptr_t value: the nullptr literal, L Dn E (as GCC).
// CHECK-DAG: define {{.*}} @"??$f@$RLDmvlLDnEE@@@YAHXZ"
// ITANIUM-DAG: define {{.*}} @_Z1fILDmvlLDnEEEiv(
int use_reflections() {
  return g<std::meta::info>() + f<^^n::A>() + f<^^int>() + f<^^n::v>() +
         f<std::meta::info{}>() + f<^^::>() + f<^^n>() + f<^^n::TT>() +
         f<^^n::e1>() + h<WithInfo{^^int}>() +
         f<std::meta::reflect_constant(nullptr)>();
}

struct S {
  int x = 1;
  int written() const { return x; }
  consteval {
    std::meta::queue_injection(^^{
      int added() const { return x + 1; }
      static int added_static() { return 5; }
      bool operator==(int i) const { return x == i; }
      friend int added_friend(const S &s) { return s.x * 3; }
      static inline int added_sdm = 6;
      struct Nested { int nested_fn() const { return 9; } };
    });
  }
};

// CHECK-DAG: define {{.*}} @"?written@S@@QEBAHXZ"
// CHECK-DAG: define {{.*}} @"?added@[abi:inj{{[0-9a-f]+}}]@S@@QEBAHXZ"
// CHECK-DAG: define {{.*}} @"?added_static@[abi:inj{{[0-9a-f]+}}]@S@@SAHXZ"
// CHECK-DAG: define {{.*}} @"??8[abi:inj{{[0-9a-f]+}}]@S@@QEBA_NH@Z"
// CHECK-DAG: define {{.*}} @"?added_friend@[abi:inj{{[0-9a-f]+}}]@@YAHAEBUS@@@Z"
// CHECK-DAG: @"?added_sdm@[abi:inj{{[0-9a-f]+}}]@S@@2HA"
// CHECK-DAG: define {{.*}} @"?nested_fn@Nested@[abi:inj{{[0-9a-f]+}}]@S@@QEBAHXZ"
// CHECK-DAG: define {{.*}} @"?use_nested@@YAHUNested@[abi:inj{{[0-9a-f]+}}]@S@@@Z"
int use_nested(S::Nested n) { return n.nested_fn(); }
int use_added() {
  S s;
  return s.written() + s.added() + S::added_static() + (s == 1) +
         added_friend(s) + S::added_sdm;
}
