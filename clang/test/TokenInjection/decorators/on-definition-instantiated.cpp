// Spec 9.3, 12.4 (DECO-4): on_definition runs when a specialization gets its
// definition from instantiation: members of a class template specialization
// (defined in or out of the class) and function template specializations,
// also one instantiated at the end of the translation unit; the decorators
// of a function template declared before its definition run on its
// specializations (on_finalize as well). Both modes.
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -fsyntax-only -Xclang -verify %s
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -fexperimental-macro-support -fsyntax-only -Xclang -verify %s
#include <meta>
#include <string>
using namespace std::meta;
consteval void def(info c) { warning_at(^^{ x }[0], std::string("def: ") + std::string(display_string_of(c))); }
consteval void fin(info c) { warning_at(^^{ x }[0], std::string("fin: ") + std::string(display_string_of(c))); }
consteval decorator_result od(info) { return on_definition(^^def).with_next(on_finalize(^^fin)); }
// expected-warning@13 {{def: TM<int>::mf}}
// expected-warning@13 {{def: TM2<int>::mf}}
// expected-warning@13 {{def: TM2<int>::s}}
// expected-warning@13 {{def: ft2}}
// expected-warning@13 {{def: ft3}}
// expected-warning@13 {{def: ft5}}
// expected-warning@14 {{fin: TM<int>::mf}}
// expected-warning@14 {{fin: TM2<int>::mf}}
// expected-warning@14 {{fin: TM2<int>::s}}
// expected-warning@14 {{fin: ft2}}
// expected-warning@14 {{fin: ft3}}
// expected-warning@14 {{fin: ft5}}
template <class T> struct TM { @od int mf(); };
template <class T> int TM<T>::mf() { return 1; }
template <class T> struct TM2 { @od int mf() { return 1; } @od static int s; };
template <class T> int TM2<T>::s = 1;
template <class T> @od int ft2(T) { return 1; }
template <class T> @od int ft3(T);
template <class T> int ft3(T) { return 1; }
template <class T> @od constexpr int ft5(T) { return 1; }
static_assert(ft5(1) == 1);
int u = TM<int>{}.mf() + TM2<int>{}.mf() + TM2<int>::s + ft2(1) + ft3(1);
