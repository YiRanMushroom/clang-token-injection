// An explicit instantiation definition of a class template specialization
// defines the member functions a decorator added to it, as it defines the
// members of the template, and reads their bodies, so their errors are
// reported.
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify %s
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -DOK -S -emit-llvm %s -o - | FileCheck %s

#include <meta>

consteval std::meta::decorator_result add(std::meta::info) {
  return std::meta::add_members(^^{
  public:
    int f() const { return 1; }
    int g() const { return f() + 1; }
    static int h() { return 3; }
  });
}

template <class T> @add struct W { int written() { return 0; } };
template struct W<int>;

// CHECK-DAG: define weak_odr {{.*}} @_ZN1WIiE7writtenEv(
// CHECK-DAG: define {{.*}} @_ZNK1WIiE1f{{.*}}Ev(
// CHECK-DAG: define {{.*}} @_ZNK1WIiE1g{{.*}}Ev(
// CHECK-DAG: define {{.*}} @_ZN1WIiE1h{{.*}}Ev(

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
