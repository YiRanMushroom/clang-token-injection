// REQUIRES: cxx-stdlib
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators --precompile m.cppm -o m.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators -fsyntax-only -fmodule-file=m=m.pcm user.cpp -Xclang -verify

// Review items M1 (an exported declaration injected into a namespace from
// outside it is visible to importers) and M2 (a macro call in a class
// template of an importer that does not include <meta>).

//--- m.cppm
module;
#include <meta>
export module m;
namespace ns { }
consteval { queue_injection(^^ns, ^^{ export constexpr int v = 1; }); }
namespace ns2 { consteval { queue_injection(^^{ export constexpr int w = 2; }); } }
static_assert(std::meta::is_exported(^^ns::v) && std::meta::is_exported(^^ns2::w));
consteval std::meta::token_sequence twice_impl(std::meta::token_sequence, std::meta::token_sequence a) {
  return ^^{ (\(a)) * 2 };
}
export consteval twice!(int) = twice_impl;

//--- user.cpp
// expected-no-diagnostics
import m;
static_assert(ns::v + ns2::w == 3);
template <class T> constexpr T f(T t) { return twice!(t); }
template <class T> struct S { T t; constexpr T g() const { return twice!(t); } };
template <class T> struct R { static constexpr T c = twice!(T(4)); T after = c; };
static_assert(f(1) == 2 && S<int>{2}.g() == 4 && R<int>::c == 8 && R<int>{}.after == 8);
