// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify %s

// Spec 0.1: a macro call nested in the arguments of a typed macro (3.4) runs
// once, not once per read of the arguments, so nesting costs linear time
// (PERF-MACRO-NESTED-REEXPAND). Each case below takes 2^30 expansions
// when every read expands the nested calls again.

// expected-no-diagnostics
#include <meta>
using seq = std::meta::token_sequence;

struct W { int v; };
consteval seq add_w(seq l, seq r) { return ^^{ W{ (\(l)).v + (\(r)).v } }; }
consteval operator+(W, W) = add_w;
consteval seq idf(seq, seq a) { return ^^{ (\(a)) }; }
consteval id!(W) = idf;
consteval id!(int) = idf;
constexpr W w{1};

// Typed calls nested in typed calls.
static_assert(id!(id!(id!(id!(id!(id!(id!(id!(id!(id!(id!(id!(id!(id!(id!(id!(id!(id!(id!(id!(id!(id!(id!(id!(id!(id!(id!(id!(id!(id!(1)))))))))))))))))))))))))))))) == 1);

// Operator calls (3.6) whose left operand is a typed call.
static_assert(((id!((id!((id!((id!((id!((id!((id!((id!((id!((id!((id!((id!((id!((id!((id!((id!((id!((id!((id!((id!((id!((id!((id!((id!((id!((id!((id!((id!((id!((id!(w) + w)) + w)) + w)) + w)) + w)) + w)) + w)) + w)) + w)) + w)) + w)) + w)) + w)) + w)) + w)) + w)) + w)) + w)) + w)) + w)) + w)) + w)) + w)) + w)) + w)) + w)) + w)) + w)) + w)) + w)).v == 31);

// An operator call whose right operand is a nest of typed calls.
static_assert(((w + id!(id!(id!(id!(id!(id!(id!(id!(id!(id!(id!(id!(id!(id!(id!(id!(id!(id!(id!(id!(id!(id!(id!(id!(id!(id!(id!(id!(id!(id!(w)))))))))))))))))))))))))))))))).v == 2);

// A nested call copied to where its arguments mean something else: the copy
// uses the result of the call's one run (spec 0.1).
consteval seq one(seq, seq) { return ^^{ 1 }; }
consteval seq two(seq, seq) { return ^^{ 2 }; }
consteval which!(int) = one;
consteval which!(double) = two;
consteval seq as_int(seq, seq a) { return ^^{ int(\(a)) }; }
consteval seq as_double(seq, seq a) { return ^^{ double(\(a)) }; }
consteval show!(int) = as_int;
consteval show!(double) = as_double;
consteval seq in_lambda(seq, seq a) { return ^^{ [](int x) { return \(a); }(0) }; }
consteval lambda!(double) = in_lambda;
constexpr double x = 1.5;
// show!(x) runs in lambda!'s read for types, where x is the double variable:
// double(x). In the lambda that result is used again, so the lambda returns
// a double and which! chooses two.
static_assert(which!(lambda!(show!(x))) == 2);

// Calls with template arguments, nested.
template <class T> consteval seq tid_impl(seq, seq a) { return ^^{ (\(a)) }; }
template <class T> consteval tid!(T) = tid_impl<T>;
static_assert(tid<int>!(tid<int>!(tid<int>!(tid<int>!(tid<int>!(tid<int>!(tid<int>!(tid<int>!(tid<int>!(tid<int>!(tid<int>!(tid<int>!(tid<int>!(tid<int>!(tid<int>!(tid<int>!(tid<int>!(tid<int>!(tid<int>!(tid<int>!(tid<int>!(tid<int>!(tid<int>!(tid<int>!(tid<int>!(tid<int>!(tid<int>!(tid<int>!(tid<int>!(tid<int>!(1)))))))))))))))))))))))))))))) == 1);

// Receiver calls whose typed argument holds the next one.
consteval seq m_impl(seq r, seq a) { return ^^{ ((\(r)).v + (\(a))) }; }
consteval m!(this const W&, int) = m_impl;
static_assert(w.m!(w.m!(w.m!(w.m!(w.m!(w.m!(w.m!(w.m!(w.m!(w.m!(w.m!(w.m!(w.m!(w.m!(w.m!(w.m!(w.m!(w.m!(w.m!(w.m!(w.m!(w.m!(w.m!(w.m!(w.m!(w.m!(w.m!(w.m!(w.m!(w.m!(0)))))))))))))))))))))))))))))) == 30);
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify %s
