// Converted from gcc/testsuite/g++.dg/token-injection/template-interp-dependent.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// P4380R1 §2 — inside a template, interpolated expressions take part in substitution; plain tokens do not
// P4380R1 does not say when a dependent interpolated expression is evaluated
// (diff report §6 item 6).  The examples (§2.1 `inject_Vtable(^^Iface)`, §2.7
// `members_of(^^std::vector<T>, ...)`) need "after substitution", which is
// what this test checks.

#include <meta>
#include <type_traits>

// Token sequence as a value, produced by a function template.
template <int N>
consteval std::meta::token_sequence numbered() { return ^^{ \(std::meta::id("v", N)) N }; }
static_assert(numbered<1>() == ^^{ v1 N });      // the bare `N` stays the identifier N
static_assert(numbered<7>() == ^^{ v7 N });
static_assert(numbered<1>() != numbered<2>());

template <class T>
consteval std::meta::token_sequence type_tokens() { return ^^{ \(^^T) T }; }
static_assert(type_tokens<int>() == type_tokens<int>());
static_assert(type_tokens<int>() != type_tokens<long>());
static_assert(type_tokens<int>().size() == 2);   // one entity token, one identifier

// Injection driven by dependent values.
template <class T, int N>
struct Sized {
  consteval {
    queue_injection(^^{ static constexpr int size = \(std::meta::reflect_constant(static_cast<int>(sizeof(T)))); });
    queue_injection(^^{ using type = \(^^T); });
    queue_injection(^^{ \(^^T) \(std::meta::id("arr", N))[\(std::meta::reflect_constant(N))]; });
  }
};
static_assert(Sized<char, 3>::size == 1);
static_assert(Sized<long, 3>::size == sizeof(long));
static_assert(std::is_same_v<Sized<char, 3>::type, char>);
static_assert(std::is_same_v<decltype(Sized<char, 3>::arr3), char[3]>);
static_assert(std::is_same_v<decltype(Sized<int, 5>::arr5), int[5]>);
