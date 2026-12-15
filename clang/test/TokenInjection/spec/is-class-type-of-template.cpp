// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -verify %s
// expected-no-diagnostics

// is_class_type, is_union_type and is_enum_type of a dependent class of a
// template (the scope of a macro call in a class template's member list, at
// the definition): what it is declared as, whatever its arguments.
#include <meta>
using seq = std::meta::token_sequence;
using std::meta::info;
consteval seq chk_impl(seq, seq, std::meta::access_context ctx = std::meta::access_context::current()) {
  info s = ctx.scope();
  return std::meta::is_enum_type(s)    ? ^^{ static constexpr int k = 0; }
         : std::meta::is_class_type(s) ? ^^{ static constexpr int k = 1; }
         : std::meta::is_union_type(s) ? ^^{ static constexpr int k = 3; }
                                       : ^^{ static constexpr int k = 2; };
}
consteval chk!(...) = chk_impl;
template <class T> struct HostT { chk!() };
template <class T> union HostU { chk!() };
struct N { chk!() };
static_assert(HostT<int>::k == 1 && HostU<int>::k == 3 && N::k == 1);
template <class T> struct S {};
template <class T> constexpr bool c = std::meta::is_class_type(^^S<T>) && !std::meta::is_union_type(^^S<T>) &&
                                      !std::meta::is_enum_type(^^S<T>);
static_assert(c<int>);
