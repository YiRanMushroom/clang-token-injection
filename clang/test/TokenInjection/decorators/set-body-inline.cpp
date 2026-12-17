// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -fdecorators -S -emit-llvm -o - %s | FileCheck %s
// A body given by set_body to a member function declared in its class is a
// definition in the class: the function is inline, so a class in a header can
// be used from several translation units. At namespace scope it is not.

#include <meta>

consteval std::meta::decorator_result sb(std::meta::info f) {
  std::meta::set_body(f, ^^{ { return 42; } });
  return std::meta::keep();
}

struct S { @sb int m(); };
template <class T> struct B { @sb int m(); };
consteval std::meta::decorator_result add(std::meta::info) {
  return std::meta::add_members(^^{ public: @::sb int added(); });
}
@add struct A { };
@sb int free_function();

int use() { return S().m() + B<int>().m() + A().added() + free_function(); }

// CHECK-DAG: define linkonce_odr {{.*}}i32 @_ZN1S1mEv(
// CHECK-DAG: define linkonce_odr {{.*}}i32 @_ZN1BIiE1mEv(
// CHECK-DAG: define linkonce_odr {{.*}}i32 @_ZN1A{{.*}}added{{.*}}(
// CHECK-DAG: define dso_local {{.*}}i32 @_Z13free_functionv(
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -Xclang -fdecorators -S -emit-llvm -o - %s | FileCheck %s
