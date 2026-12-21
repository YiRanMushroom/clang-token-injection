// A member that a decorator adds to a specialization belongs to that
// specialization alone, as a member of an explicitly specialized class does:
// it is defined outside the class without 'template<>'. A member the
// specialization has from its template still needs 'template<>'.
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -fsyntax-only -Xclang -verify -DPATTERN %s
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -S -emit-llvm -o - %s | FileCheck %s
#include <meta>
using namespace std::meta;

consteval decorator_result decl_f(info) {
  return add_members(^^{ public: int f(); static int s; static const int c; });
}
template <class T> @decl_f struct B { };

// Added members carry the [abi:inj...] tag (15.2).
// CHECK-DAG: @_ZN1BIiE1sB19inj{{[0-9a-f]+}}E = dso_local global i32 4
// CHECK-DAG: @_ZN1BIiE1cB19inj{{[0-9a-f]+}}E = dso_local constant i32 5
// CHECK-DAG: define {{.*}} @_ZN1BIiE1fB19inj{{[0-9a-f]+}}Ev(
int B<int>::f() { return 3; }
int B<int>::s = 4;
const int B<int>::c = 5;
int use() { return B<int>{}.f() + B<int>::s + B<int>::c; }

#ifdef PATTERN
template <class T> struct P { int g(); };
int P<int>::g() { return 1; } // expected-error {{template specialization requires 'template<>'}}
#endif
