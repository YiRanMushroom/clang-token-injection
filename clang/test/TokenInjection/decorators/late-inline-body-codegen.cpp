// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fdecorators -triple x86_64-linux-gnu -emit-llvm -o - %s | FileCheck %s
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fdecorators -fexperimental-macro-support -triple x86_64-linux-gnu -emit-llvm -o - %s | FileCheck %s

// A member function on_instantiation adds to a class template specialization
// has its body read where it is used. A virtual one is used by the vtable at
// the end of the translation unit, after the last top-level declaration:
// CodeGen still emits it (it asserted that no inline definition was left).

#include <meta>
using namespace std::meta;

consteval decorator_result over(info) {
  return add_members(^^{ int f() const { return 2; } });
}
consteval decorator_result root(info r) {
  if (is_class_template(r))
    return on_instantiation(^^root);
  return add_members(^^{ virtual int f() const { return 1; } })
      .with_next(on_derived(^^over));
}
template <class T> @root struct TB {};
struct TBD : TB<int> {};
int direct() { TBD x; return x.f(); }
int virt(const TB<int> &b) { return b.f(); }

// A destructor and a derived class template, too.
template <class T> @root struct TV { virtual ~TV() = default; };
template <class T> struct TVD : TV<T> {};
int derived() { TVD<long> x; return x.f(); }

// CHECK-DAG: define linkonce_odr {{.*}}i32 @_ZNK3TBD1fEv(
// CHECK-DAG: define linkonce_odr {{.*}}i32 @_ZNK2TBIiE1fEv(
// CHECK-DAG: @_ZTV2TBIiE = linkonce_odr {{.*}} @_ZNK2TBIiE1fEv
// CHECK-DAG: define linkonce_odr {{.*}}i32 @_ZNK2TVIlE1fEv(
// CHECK-DAG: define linkonce_odr {{.*}}i32 @_ZNK3TVDIlE1fEv(
