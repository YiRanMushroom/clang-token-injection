// Converted from gcc/testsuite/g++.dg/modules/tokseq-5_a.H, tokseq-5_b.C by dg2lit.py
// XFAIL: *
// clang: fails on decorator results on_derived/discard, std::meta::annotate and decorators in templates (w4 area), not on operator macros.
// clang: needs operator macros and decorators in a header unit (T2-OPER, T4-DEC, T4-ADD, T6-DEC).
// REQUIRES: cxx-stdlib-run
// RUN: rm -rf %t
// RUN: split-file --leading-lines %s %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fproc-macro -Xclang -fmetaclass -fmodule-header -Xclang -verify %t/tokseq-5_a.H -o %t/tokseq-5_a.pcm
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -fproc-macro -Xclang -fmetaclass -fmodule-file=%t/tokseq-5_a.pcm -Wno-experimental-header-units %t/tokseq-5_b.cpp -o %t/tokseq-5_b.out
// RUN: %t/tokseq-5_b.out

//--- tokseq-5_a.H
// expected-no-diagnostics
//
// Macros and decorators in a header unit.
// dg2lit: was { dg-module-cmi {} }

#include <meta>
using seq = std::meta::token_sequence;
using std::meta::info;

consteval seq sq(seq, seq a) { return ^^{ ((\(a)) * (\(a))) }; }
consteval seq getv(seq r, seq) { return ^^{ \(r).v }; }
consteval seq twice_impl(seq, seq a) { return ^^{ (\(a)) * 2 }; }
consteval twice!(int) = twice_impl;
struct W { int v; };
consteval seq inc_impl(seq r, seq) { return ^^{ \(r).v + 1 }; }
consteval operator++(W, int) = inc_impl;
template <class T> constexpr int waiting(T t) { return t.getv!() + 1; }

consteval std::meta::decorator_result add_z(info) { return std::meta::add_members(^^{ int z = 3; }); }
consteval std::meta::decorator_result derived_fn(info d) {
  return std::meta::add_members(^^{ static constexpr int derived_from_root = 1; });
}
consteval std::meta::decorator_result registry_root(info) { return std::meta::on_derived(^^derived_fn); }
consteval seq zmacro(seq, info) { return ^^{ @add_z }; }

@add_z struct HZ { int a; };
@registry_root struct HRoot { int r; };
consteval std::meta::decorator_result dis(info) { return std::meta::discard(); }
struct HMod {
  int x = 1;
  @dis int gone() const { return 2; }	// not a data member: adversarial round 1, rule 7
  consteval {
    std::meta::annotate(^^HMod, std::meta::reflect_constant(42));
  }
};
template <class T> @add_z struct HT { T t; };

//--- tokseq-5_b.cpp
//
//

import "tokseq-5_a.H";
struct S { int v; };
static_assert(sq!(1 + 2) == 9);
constexpr S s{7};
static_assert(s.getv!() == 7);
static_assert(twice!(1 + 2) == 6);
constexpr W w{5};
static_assert(w++ == 6);
static_assert(waiting(s) == 8);
@add_z struct A { int a; };
static_assert(A{}.z == 3);
@zmacro{} struct B { int b; };
static_assert(B{}.z == 3);
static_assert(HZ{}.z == 3);
struct D : HRoot {};
static_assert(D::derived_from_root == 1);
// gone (a member function: adversarial round 1, rule 7) was discarded
// after completion: its name is unbound.
static_assert(sizeof(HMod) == sizeof(int));
// (An importer still finds the name gone: KNOWN_ISSUES 452.)
static_assert(std::meta::annotations_of(^^HMod).size() == 1);
static_assert(HT<int>{}.z == 3);
int main() { return sq!(2) - 4; }
