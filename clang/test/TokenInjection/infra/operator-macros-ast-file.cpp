// REQUIRES: cxx-stdlib
// An operator macro declared in a PCH or in a module is selected in the
// translation unit that reads it: the AST file says that it declares operator
// macros, and only then are operators probed for them.

// RUN: rm -rf %t
// RUN: split-file %s %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -x c++-header %t/h.h -Xclang -emit-pch -o %t/h.pch
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -include-pch %t/h.pch %t/main.cpp
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection --precompile -x c++-module %t/m.cppm -o %t/m.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -fmodule-file=m=%t/m.pcm %t/use.cpp

//--- h.h
#include <meta>
struct W { int v; };
consteval std::meta::token_sequence add_w(std::meta::token_sequence l,
                                          std::meta::token_sequence r) {
  return ^^{ W{ (\(l)).v + (\(r)).v + 100 } };
}
consteval operator+(W, W) = add_w;

//--- main.cpp
// expected-no-diagnostics
constexpr W a{1}, b{2};
static_assert((a + b).v == 103);
template <class T> constexpr int sum(T x, T y) { return (x + y).v; }
static_assert(sum(a, b) == 103);

//--- m.cppm
module;
#include <meta>
export module m;
export struct W { int v; };
consteval std::meta::token_sequence add_w(std::meta::token_sequence l,
                                          std::meta::token_sequence r) {
  return ^^{ W{ (\(l)).v + (\(r)).v + 100 } };
}
export consteval operator+(W, W) = add_w;

//--- use.cpp
// expected-no-diagnostics
import m;
constexpr W a{1}, b{2};
static_assert((a + b).v == 103);
template <class T> constexpr int sum(T x, T y) { return (x + y).v; }
static_assert(sum(a, b) == 103);
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: rm -rf %t
// RUN: split-file %s %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -x c++-header %t/h.h -Xclang -emit-pch -o %t/h.pch
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify -include-pch %t/h.pch %t/main.cpp
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support --precompile -x c++-module %t/m.cppm -o %t/m.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify -fmodule-file=m=%t/m.pcm %t/use.cpp
