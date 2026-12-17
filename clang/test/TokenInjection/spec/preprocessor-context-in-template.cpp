// Spec 3.9 (MACRO-7, review B1; -fexperimental-macro-support): in a
// template, current_preprocessor_context() is where the construct that calls
// it is written in the template, also when it runs at an instantiation: a
// plain block in a class template and in a function template, a macro call
// and an operator macro; and in a module's template instantiated by an
// importer. Each part checks the line the context gives against the line
// the construct is written on.
// REQUIRES: cxx-stdlib
// RUN: rm -rf %t && split-file %s %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -fexperimental-macro-support -fsyntax-only -Xclang -verify %t/tu.cpp
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -fexperimental-macro-support --precompile %t/m.cppm -o %t/m.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -fexperimental-macro-support -fsyntax-only -fmodule-file=m=%t/m.pcm -Xclang -verify %t/use.cpp

//--- tu.cpp
// expected-no-diagnostics
#include <meta>
using seq = std::meta::token_sequence;
#define LN __LINE__
constexpr auto lib = std::meta::current_preprocessor_context();
consteval seq line_here() {
  auto user = std::meta::current_preprocessor_context();
  return std::meta::preprocess(std::meta::macro_definitions_of(lib),
                               std::meta::translation_unit_of(user),
                               std::meta::evaluation_place_of(user),
                               std::meta::tokenize("LN"));
}
template <class T> struct S {
  consteval { std::meta::queue_injection(^^{ static constexpr int line = \(line_here()) - __LINE__; }); }
};
template <class T> constexpr int f() {
  int r = 1;
  consteval { std::meta::queue_injection(^^{ r = \(line_here()) - __LINE__; }); }
  return r;
}
@std::meta::macro consteval seq where(seq, seq) { return line_here(); }
template <class T> constexpr int g() { return where!() - __LINE__; }
struct W { int v; };
consteval seq wl(seq, seq) { return line_here(); }
consteval operator+(W, W) = wl;
template <class T> constexpr int h(T a) { return a + a - __LINE__; }
static_assert(S<int>::line == 0 && f<int>() == 0 && g<int>() == 0 &&
              h(W{}) == 0);

//--- m.cppm
module;
#include <meta>
export module m;
using seq = std::meta::token_sequence;
#define LN __LINE__
constexpr auto lib = std::meta::current_preprocessor_context();
export consteval seq line_here() {
  auto user = std::meta::current_preprocessor_context();
  return std::meta::preprocess(std::meta::macro_definitions_of(lib),
                               std::meta::translation_unit_of(user),
                               std::meta::evaluation_place_of(user),
                               std::meta::tokenize("LN"));
}
export template <class T> constexpr int f() {
  int r = 1;
  consteval { std::meta::queue_injection(^^{ r = \(line_here()) - __LINE__; }); }
  return r;
}

//--- use.cpp
// expected-no-diagnostics
import m;


static_assert(f<int>() == 0);
