// Converted from gcc/testsuite/g++.dg/modules/tokseq-2_a.C, tokseq-2_b.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: rm -rf %t
// RUN: split-file --leading-lines %s %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fproc-macro --precompile -Xclang -verify %t/tokseq-2_a.cppm -o %t/mac.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fproc-macro -c %t/mac.pcm -o %t/mac.o
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -fproc-macro -fmodule-file=mac=%t/mac.pcm %t/tokseq-2_b.cpp %t/mac.o -o %t/tokseq-2_b.out
// RUN: %t/tokseq-2_b.out

//--- tokseq-2_a.cppm
// expected-no-diagnostics
//
// Macros of every kind exported from a module interface: raw-token,
// receiver, expression macros (free, friend), operator macros.

module;
#include <meta>
export module mac;
// dg2lit: was { dg-module-cmi mac }
export using seq = std::meta::token_sequence;
using namespace std::meta;

// raw-token macro
export consteval seq sq(seq, seq a) { return ^^{ ((\(a)) * (\(a))) }; } export consteval sq!(...) = sq;
// receiver macro
export consteval seq getv(seq r, seq) { return ^^{ \(r).v }; } export consteval getv!(this auto&&, ...) = getv;
// expression macros: free, friend
consteval seq twice_impl(seq, seq a) { return ^^{ (\(a)) * 2 }; }
export consteval twice!(int) = twice_impl;
consteval seq neg_impl(seq r, seq a) { if (r.size() == 0) r = a; return ^^{ -(\(r).v) }; }
export struct M { int v;
  friend consteval fneg!(this const M&) = neg_impl; friend consteval fneg_of!(const M&) = neg_impl;
};
// operator macro
export struct W { int v; };
consteval seq inc_impl(seq r, seq) { return ^^{ \(r).v + 1 }; }
export consteval operator++(W, int) = inc_impl;
consteval seq add_impl(seq r, seq a) { return ^^{ (\(r).v * 10 + \(a).v) }; }
export consteval operator+(W, W) = add_impl;

//--- tokseq-2_b.cpp
//
//

#include <meta>
import mac;
struct S { int v; };
static_assert(sq!(1 + 2) == 9);
constexpr S s{7};
static_assert(s.getv!() == 7);
static_assert(twice!(1 + 2) == 6);
constexpr M m{4};
static_assert(m.fneg!() == -4);
// fneg_of!(m): a friend is found only through a receiver or an operand
// (no argument-dependent lookup for name!(...), P3294 89891be).
constexpr W w{5};
static_assert(w++ == 6);
static_assert(w + W{3} == 53);
template <class T> constexpr int tw(T t) { return t + t; }
static_assert(tw(W{2}) == 22);
static_assert(tw(2) == 4);
int main() { return sq!(2) - 4; }
