// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

// Spec 3a.2 (-fexperimental-macro-support): a generic lambda with a
// capture-default in a template, whose body is kept, captures what its tokens
// name, macro arguments included, also in the specialization of the
// template; only an expansion adds a name, which it does not capture.
#include <meta>
using seq = std::meta::token_sequence;
consteval seq id_impl(seq, seq a) { return ^^{ (\(a)) }; }
consteval id!(...) = id_impl;
consteval seq qid_impl(seq, seq a) { queue_injection(^^{ (\(a)) }); return ^^{}; }
consteval qid!(...) = qid_impl;
template <class T> constexpr int f1(T t) { int k = 3; auto g = [&](auto u) { return id!(u + k); }; return g(t); }
template <class T> constexpr int f2(T t) { int k = 3; auto g = [&](auto u) { return qid!(u + k); }; return g(t); }
template <class T> constexpr int f3(T t) { int k = 3; auto g = [=](auto u) { return id!(u + k) + k; }; return g(t); }
static_assert(f1(1) == 4 && f2(1) == 4 && f3(1) == 7);

consteval seq usek_impl(seq, seq) { return ^^{ (k) }; }
consteval usek!(...) = usek_impl;
consteval seq qk_impl(seq, seq) { queue_injection(^^{ (k) }); return ^^{}; }
consteval qk!(...) = qk_impl;
template <class T> int e1(T t) { int k = 3; auto g = [&](auto u) { return u + usek!(); }; return g(t); } // expected-error {{the expansion of macro 'usek!' uses 'k', which this lambda does not capture}}
template <class T> int e2(T t) { int k = 3; auto g = [&](auto u) { return u + qk!(); }; return g(t); }   // expected-error {{tokens injected here use 'k', which this lambda does not capture}}
int x = e1(1) + e2(1);
