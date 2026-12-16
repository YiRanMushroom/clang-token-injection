// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -fexperimental-macro-support -fsyntax-only -Xclang -verify %s
// expected-no-diagnostics

// Spec 3a.5 with -fexperimental-macro-support (archive behavior-restrictive.md
// 3a.5 "with the option: OK"): name<T>!(...) whose template arguments depend
// on a template parameter is template code, read for each specialization: in
// a function body, a member list, and tokens add_members adds to a class
// template (12.1) or a consteval block queues.
#include <meta>
using seq = std::meta::token_sequence;
using namespace std::meta;
template <class T> consteval seq size_impl(seq, seq) { return ^^{ sizeof(\(^^T)) }; }
template <class T> consteval sz!(...) = size_impl<T>;
consteval seq fld_impl(seq, seq) { return ^^{ int extra = 3; }; }
template <class U> consteval fld!(...) = fld_impl;

template <class T> constexpr int f() { return sz<T>!(); }
template <class T> struct S { fld<T>!() };
template <class T> constexpr int g() { int n = sz<T>!(); return n; }
static_assert(f<int>() == 4 && S<int>{}.extra == 3 && g<long>() == 8);

consteval decorator_result add(info) {
  return add_members(^^{ fld<T>!() constexpr int m() const { return sz<T>!(); } });
}
@add template <class T> struct A { };
template <class T> struct Q {
  consteval { queue_injection(^^{ fld<T>!() constexpr int m() const { return sz<T>!(); } }); }
};
static_assert(A<int>{}.extra == 3 && A<long>{}.m() == 8);
static_assert(Q<int>{}.extra == 3 && Q<short>{}.m() == 2);
// A specialization made from a partial specialization has its own pattern.
template <class T> struct A<T *> { int own = 1; };
static_assert(A<int *>{}.own == 1);
