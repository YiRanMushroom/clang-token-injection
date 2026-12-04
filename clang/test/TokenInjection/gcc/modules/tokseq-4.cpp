// Converted from gcc/testsuite/g++.dg/modules/tokseq-4_a.C, tokseq-4_b.C by dg2lit.py
// XFAIL: *
// clang: needs decorated class templates across modules (T4-DEC, T4-ADD, T3-INST, T6-DEC).
// REQUIRES: cxx-stdlib-run
// RUN: rm -rf %t
// RUN: split-file --leading-lines %s %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass --precompile -Xclang -verify %t/tokseq-4_a.cppm -o %t/tm.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass -c %t/tm.pcm -o %t/tm.o
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass -fmodule-file=tm=%t/tm.pcm %t/tokseq-4_b.cpp %t/tm.o -o %t/tokseq-4_b.out
// RUN: %t/tokseq-4_b.out

//--- tokseq-4_a.cppm
// expected-no-diagnostics
//
// Class templates decorated in a module (decorators after the
// template-head, on_instantiation, on_derived) instantiated in the
// importer; members discarded by their own decorators (a member function,
// an alias); a function template with a decorator after the
// template-head.

module;
#include <meta>
export module tm;
// dg2lit: was { dg-module-cmi tm }
using namespace std::meta;
using std::meta::info;

consteval int ndata(info c) {
  return nonstatic_data_members_of(c, access_context::unchecked()).size();
}
consteval decorator_result add_z(info) { return add_members(^^{ int z = 3; }); }
consteval decorator_result inst_fn(info s) {
  return add_members(^^{ static constexpr int inst = \(std::meta::reflect_constant(ndata(s))); });
}
consteval decorator_result per_inst(info) { return on_instantiation(^^inst_fn); }
consteval decorator_result mem_fn(info m) {
  return define_outside(^^{ });
}
consteval decorator_result derived_fn(info d) {
  return add_members(^^{ static constexpr int derived_from_root = 1; });
}
consteval decorator_result registry_root(info) { return on_derived(^^derived_fn); }

// decorators after the template-head: per specialization in the importer
export template <class T> @add_z struct TA { T t; };
// on_instantiation attached in the module
export @per_inst template <class T> struct TI { T a, b; };
// on_derived on a class template
export @registry_root template <class T> struct RootT { T r; };
export @registry_root struct Root { int r; };

// member function, alias and member function declaration discarded by
// their own decorators
consteval decorator_result dis(info) { return discard(); }
export struct R { @dis constexpr int first() const { return 1; } constexpr int second() const { return 2; } };
export struct R2 {
  @dis using gone_t = int;
  @dis void gone_f();
  int keep = 4;
};

// a function template with a decorator after the template-head: runs on
// each specialization used, in the importer
consteval decorator_result mark(info) {
  return define_outside(^^{ constexpr bool used_fid = true; });
}
export template <class T> @mark T fid(T t) { return t; }

//--- tokseq-4_b.cpp
//
//

#include <meta>
import tm;
using namespace std::meta;

static_assert(TA<int>{}.z == 3);
static_assert(TA<long>{}.z == 3);
static_assert(TI<char>::inst == 2);
struct D : Root {};
static_assert(D::derived_from_root == 1);
struct DT : RootT<int> {};
static_assert(DT::derived_from_root == 1);
template <class T> struct DTT : Root { T x; };
static_assert(DTT<int>::derived_from_root == 1);
static_assert(members_of(^^R, access_context::unchecked()).size() >= 1);
template <class T> concept has_first = requires (T t) { t.first(); };
static_assert(!has_first<R>);
static_assert(R{}.second() == 2);
template <class T> concept has_gone = requires { typename T::gone_t; };
static_assert(!has_gone<R2>);
static_assert(R2{}.keep == 4);
int fx = fid(1);
static_assert(used_fid);
int main() {}
