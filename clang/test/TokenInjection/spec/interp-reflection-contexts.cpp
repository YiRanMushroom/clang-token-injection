// REQUIRES: cxx-stdlib
// RUN: rm -rf %t && split-file %s %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify %t/ctx.cpp
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -include %t/hdr.h %t/use.cpp
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -x c++-header %t/hdr.h -o %t/hdr.pch
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -include-pch %t/hdr.pch %t/use.cpp
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection --precompile %t/m.cppm -o %t/m.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -fmodule-file=am=%t/m.pcm %t/usemod.cpp
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -x c++-header %t/hdr.h -o %t/hdr-opt.pch
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify -include-pch %t/hdr-opt.pch %t/use.cpp
//
// SWEEP-STUDY-BUGS (siblings of FIX-INTERP-REFL-TEMPLATE-ARG, spec 1.3): an
// interpolated reflection means what [: r :] means where it stands, with no
// parentheses as a template argument: a base specifier, default arguments,
// an array bound, sizeof and decltype operands, an enum's underlying type,
// an alias, noexcept and static_assert operands, variable and function
// template arguments, several and nested argument lists; in a class
// template's member list and a function template's block; in a macro's
// result; and from a header, a PCH and a module, instantiated here.

//--- ctx.cpp
// expected-no-diagnostics
#include <meta>
#include <type_traits>
using namespace std::meta;
template <int N> struct A { static constexpr int v = N; };
template <class T> struct TT { using type = T; };
template <auto... Vs> struct Vals { static constexpr int n = sizeof...(Vs); };
template <int N> constexpr int vt = N * 2;
template <int N> constexpr int ft() { return N + 1; }
struct B { int b = 9; };
constexpr int gv = 4;
namespace ns { template <class T> struct Box { T t; }; }

consteval { queue_injection(^^{
  struct D1 : \(^^B) { };                                      // a base specifier
  template <int N = \(reflect_constant(5))> struct Def { static constexpr int v = N; };   // a default template argument
  constexpr int dfa(int x = \(reflect_constant(6))) { return x; }                        // a default function argument
  int arr[\(reflect_constant(3))];                             // an array bound
  constexpr int sz = sizeof(\(^^int));                         // sizeof a type
  constexpr int szv = sizeof(\(^^gv));                         // sizeof a variable
  using dt = decltype(\(^^gv));                                // decltype of a variable
  enum E : \(^^short) { e0 };                                  // an enum's underlying type
  using al = \(^^int);                                         // an alias
  constexpr bool ne = noexcept(\(reflect_constant(1)));        // noexcept operand
  static_assert(\(reflect_constant(true)));                    // static_assert condition
  constexpr int v1 = vt<\(reflect_constant(2))>;               // a variable template's argument
  constexpr int f1 = ft<\(reflect_constant(2))>();             // a function template's explicit argument
  constexpr int v2 = \(^^vt)<3>;                               // a variable template named by a reflection
  constexpr int p1 = Vals<\(reflect_constant(1)), \(reflect_constant(2)), 3>::n;   // several arguments
  using bx = \(^^ns::Box)<\(^^int)>;                           // template and argument both interpolated
  using tt2 = TT<TT<\(^^int)>>;                                // nested argument lists
  constexpr int a2 = A<(\(reflect_constant(7)))>::v;           // parenthesized still works
  constexpr int a3 = A<\(reflect_constant(1)) * 4>::v;         // an expression starting with it
  constexpr int a4 = A<\(^^gv)>::v;                            // a constant variable as a value argument
});
}
static_assert(D1{}.b == 9 && Def<>::v == 5 && dfa() == 6 && sizeof(arr) == 3 * sizeof(int));
static_assert(sz == sizeof(int) && szv == sizeof(int) && std::is_same_v<dt, const int>);
static_assert(std::is_same_v<std::underlying_type_t<E>, short> && std::is_same_v<al, int> && ne);
static_assert(v1 == 4 && f1 == 3 && v2 == 6 && p1 == 3);
static_assert(std::is_same_v<bx, ns::Box<int>> && std::is_same_v<tt2::type, TT<int>>);
static_assert(a2 == 7 && a3 == 4 && a4 == 4);

// The same in a class template's member list and in a function template body.
template <class T> struct CT {
  consteval { queue_injection(^^{ static constexpr int m = A<\(reflect_constant(int(sizeof(T))))>::v; }); }
};
static_assert(CT<long>::m == 8);
template <class T> constexpr int fn() {
  consteval { queue_injection(^^::, ^^{ constexpr int from_fn = A<\(reflect_constant(11))>::v; }); }
  return 0;
}
constexpr int run = fn<int>();
static_assert(from_fn == 11);

//--- hdr.h
#pragma once
#include <meta>
template <int N> struct A { static constexpr int v = N; };
template <class T> struct CT {
  consteval { std::meta::queue_injection(^^{ static constexpr int m = A<\(std::meta::reflect_constant(int(sizeof(T))))>::v; }); }
};
consteval std::meta::token_sequence ai_impl(std::meta::token_sequence, std::meta::token_sequence) {
  return ^^{ A<\(std::meta::reflect_constant(12))>::v };
}
consteval ai!(...) = ai_impl;

//--- use.cpp
// expected-no-diagnostics
static_assert(CT<long>::m == 8);
static_assert(ai!() == 12);
template <class T> constexpr int g() { return ai!(); }
static_assert(g<int>() == 12);

//--- m.cppm
module;
#include <meta>
export module am;
export template <int N> struct A { static constexpr int v = N; };
export template <class T> struct CT {
  consteval { std::meta::queue_injection(^^{ static constexpr int m = A<\(std::meta::reflect_constant(int(sizeof(T))))>::v; }); }
};
consteval std::meta::token_sequence ai_impl(std::meta::token_sequence, std::meta::token_sequence) {
  return ^^{ A<\(std::meta::reflect_constant(12))>::v };
}
export consteval ai!(...) = ai_impl;

//--- usemod.cpp
// expected-no-diagnostics
import am;
static_assert(CT<long>::m == 8);
static_assert(ai!() == 12);
template <class T> constexpr int g() { return ai!(); }
static_assert(g<int>() == 12);
