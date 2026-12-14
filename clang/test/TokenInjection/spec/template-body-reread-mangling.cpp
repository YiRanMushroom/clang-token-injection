// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -S -emit-llvm -o - %s | FileCheck %s
//
// Spec 3a.2 (-fexperimental-macro-support): each specialization reads the
// body anew. Its lambdas, local classes and local statics are numbered from
// the start in each read, so f<long> mangles as it does in a translation unit
// that does not also use f<int>.
#include <meta>
using namespace std::meta;
using seq = token_sequence;

consteval seq one_impl(seq, seq) { return ^^{ 1 }; }
consteval one!(...) = one_impl;

template <class T> int f(T t) {
  auto l = [] { static int k = one!(); return ++k; };
  struct Local { static int g() { static int z = 0; return ++z; } };
  static int s = 0;
  return l() + Local::g() + ++s + (int)t;
}
int a = f(1);
int b = f(1L);

// CHECK-DAG: @_ZZZ1fIlEiT_ENKUlvE_clEvE1k =
// CHECK-DAG: @_ZZZ1fIlEiT_EN5Local1gEvE1z =
// CHECK-DAG: @_ZZ1fIlEiT_E1s =
// CHECK-DAG: define {{.*}} @_ZZ1fIlEiT_EN5Local1gEv(
// CHECK-DAG: define {{.*}} @_ZZ1fIlEiT_ENKUlvE_clEv(
// CHECK-NOT: _ZZ1fIlEiT_EN5Local1gE_0v
// CHECK-NOT: UlvE0_
