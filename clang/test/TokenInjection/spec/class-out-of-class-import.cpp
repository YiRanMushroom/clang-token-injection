// REQUIRES: cxx-stdlib
// RUN: rm -rf %t
// RUN: split-file %s %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -S -emit-llvm -o - -include %t/h.h %t/use.cpp | FileCheck %s
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -x c++-header %t/h.h -o %t/h.pch
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -S -emit-llvm -o - -include-pch %t/h.pch %t/use.cpp | FileCheck %s
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support --precompile %t/m.cppm -o %t/m.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -S -emit-llvm -o - -fmodule-file=m=%t/m.pcm %t/use-m.cpp | FileCheck %s
//
// Spec 3a.2 (-fexperimental-macro-support): a class template whose member
// list is read late, with out-of-class member definitions, written in the
// unit, in a PCH and in a module, and specialized in the unit that uses it:
// the members are those of each specialization's reading, their bodies are
// the out-of-class ones, and the code and the symbol names are those of
// ordinary members.

// CHECK-DAG: @g1 = {{.*}}global i32 16
// CHECK-DAG: @g2 = {{.*}}global i32 3
// CHECK-DAG: @g3 = {{.*}}global i64 8
// CHECK-DAG: @g4 = {{.*}}global i32 11
// CHECK-DAG: @g5 = {{.*}}global i32 18
// CHECK-DAG: @g6 = {{.*}}global i64 4
// CHECK-DAG: define {{.*}} @_ZNK1CIiE5twiceEv(
// CHECK-DAG: define {{.*}} @_ZNK1CIlE3getEv(

//--- h.h
#include <meta>
using seq = std::meta::token_sequence;
consteval seq int_impl(seq, seq) { return ^^{ int }; }
consteval seq long_impl(seq, seq) { return ^^{ long long }; }
consteval typ!(int) = int_impl;
consteval typ!(long) = long_impl;
consteval seq ten_impl(seq, seq) { return ^^{ 10 }; }
consteval ten!(...) = ten_impl;
template <class T> struct C {
  typ!(T{}) v;
  constexpr int get() const;
  constexpr int twice() const;
  constexpr int inner() const { return ten!() + 1; }
  static const int s;
  struct In;
};
template <class T> const int C<T>::s = sizeof(C<T>::v) + ten!();
template <class T> struct C<T>::In { typ!(T{}) w; };
template <class T> constexpr int C<T>::get() const { return int(v) + 1; }
template <class T> constexpr int C<T>::twice() const { return 2 * get() + ten!(); }

//--- use.cpp
constinit int g1 = C<int>{2}.twice();
constinit int g2 = C<long>{2}.get();
constinit long g3 = sizeof(C<long>::v);
constinit int g4 = C<int>{}.inner();
constinit int g5 = C<long>::s;
constinit long g6 = sizeof(C<int>::In);
int f1(const C<int> &c) { return c.twice(); }
int f2(const C<long> &c) { return c.get(); }

//--- m.cppm
module;
#include "h.h"
export module m;
export using ::C;

//--- use-m.cpp
import m;
constinit int g1 = C<int>{2}.twice();
constinit int g2 = C<long>{2}.get();
constinit long g3 = sizeof(C<long>::v);
constinit int g4 = C<int>{}.inner();
constinit int g5 = C<long>::s;
constinit long g6 = sizeof(C<int>::In);
int f1(const C<int> &c) { return c.twice(); }
int f2(const C<long> &c) { return c.get(); }
