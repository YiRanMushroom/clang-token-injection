// Converted from gcc/testsuite/g++.dg/modules/tokseq-2_a.C, tokseq-2_b.C by dg2lit.py
// XFAIL: *
// clang: needs macros of every kind across modules (T2-CALL, T2-RECV, T2-OPER, T6-SEQ).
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
// receiver, macro_expr (free, friend), operator macros.

module;
#include <meta>
export module mac;
// dg2lit: was { dg-module-cmi mac }
export using seq = std::meta::token_sequence;
using namespace std::meta;

// raw-token macro
export consteval seq sq(seq, seq a) { return ^^{ ((\(a)) * (\(a))) }; }
// receiver macro
export consteval seq getv(seq r, seq) { return ^^{ \(r).v }; }
// macro_expr: free function, friend, member
consteval seq twice_impl(seq, seq a) { return ^^{ (\(a)) * 2 }; }
export [[=std::meta::macro_expr(^^twice_impl)]] decltype(auto) twice(int) = default;
consteval seq neg_impl(seq r, seq a) { if (r.size() == 0) r = a; return ^^{ -(\(r).v) }; }
export struct M { int v;
  [[=std::meta::macro_expr(^^neg_impl)]] friend decltype(auto) fneg(const M&) = default;
};
// operator macro
export struct W { int v; };
consteval seq inc_impl(seq r, seq) { return ^^{ \(r).v + 1 }; }
export [[=std::meta::macro_expr(^^inc_impl)]] decltype(auto) operator++(W, int) = default;
consteval seq add_impl(seq r, seq a) { return ^^{ (\(r).v * 10 + \(a).v) }; }
export [[=std::meta::macro_expr(^^add_impl)]] decltype(auto) operator+(W, W) = default;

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
static_assert(fneg!(m) == -4);
constexpr W w{5};
static_assert(w++ == 6);
static_assert(w + W{3} == 53);
template <class T> constexpr int tw(T t) { return t + t; }
static_assert(tw(W{2}) == 22);
static_assert(tw(2) == 4);
int main() { return sq!(2) - 4; }
