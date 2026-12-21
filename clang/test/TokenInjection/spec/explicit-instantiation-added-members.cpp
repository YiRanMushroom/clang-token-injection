// An explicit instantiation definition of a class template specialization
// defines the members a decorator added to it (member functions, static data
// members, nested classes), as it defines the members of the template, and
// reads the bodies of the member functions, so their errors are reported.
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify %s
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -DOK -S -emit-llvm %s -o - | FileCheck %s

#include <meta>

consteval int seven() { return 7; }
consteval std::meta::decorator_result add(std::meta::info) {
  return std::meta::add_members(^^{
  public:
    int f() const { return 1; }
    int g() const { return f() + 1; }
    static int h() { return 3; }
    static inline int x = 5;
    static inline const int y = seven();
    struct N {
      int m() { return 4; }
      static inline int v = 6;
    };
  });
}

template <class T> @add struct W { int written() { return 0; } };
template struct W<int>;

// CHECK-DAG: define weak_odr {{.*}} @_ZN1WIiE7writtenEv(
// CHECK-DAG: define {{.*}} @_ZNK1WIiE1f{{.*}}Ev(
// CHECK-DAG: define {{.*}} @_ZNK1WIiE1g{{.*}}Ev(
// CHECK-DAG: define {{.*}} @_ZN1WIiE1h{{.*}}Ev(
// CHECK-DAG: @_ZN1WIiE1x{{.*}} = {{.*}}global i32 5
// CHECK-DAG: @_ZN1WIiE1y{{.*}} = {{.*}}constant i32 7
// CHECK-DAG: define {{.*}} @_ZN1WIiE1N{{.*}}1mEv(
// CHECK-DAG: @_ZN1WIiE1N{{.*}}1vE = {{.*}}global i32 6

#ifndef OK
consteval std::meta::decorator_result add_bad(std::meta::info) {
  return std::meta::add_members(^^{
  public:
    int bad() { return undeclared_name; }
  });
}
template <class T> @add_bad struct B {};    // expected-error {{use of undeclared identifier 'undeclared_name'}} expected-note {{in token sequence injected here}}
template struct B<int>;
#endif
