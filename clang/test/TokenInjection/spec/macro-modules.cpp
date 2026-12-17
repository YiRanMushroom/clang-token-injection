// REQUIRES: cxx-stdlib
// RUN: rm -rf %t
// RUN: split-file %s %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection --precompile -Xclang -verify %t/m.cppm -o %t/m.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection --precompile -Xclang -verify %t/bad.cppm -o %t/bad.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -fmodule-file=m=%t/m.pcm %t/use.cpp

// Spec 3.8 (exported macros) and 7.3 (decorators stand before export).

//--- m.cppm
module;
#include <meta>
export module m;
using seq = std::meta::token_sequence;
using namespace std::meta;

consteval seq show_int(seq, seq a) { return ^^{ (\(a)) + 1 }; }
export consteval show!(int) = show_int;
consteval hidden!(int) = show_int;

template <class T> consteval seq first_impl(seq, seq a) { return ^^{ (\(a)).front() }; }
export template <class T> consteval first!(T) = first_impl<T>;

@std::meta::macro
export consteval seq twice(seq, seq args) { return ^^{ (\(args)) * 2 }; }

@std::meta::macro
consteval seq not_exported(seq, seq) { return ^^{ 0 }; }

// In an export region the macro declarations are exported by the region.
export namespace N {
@std::meta::macro
consteval seq thrice(seq, seq args) { return ^^{ (\(args)) * 3 }; }
}
export {
@std::meta::macro
consteval seq four(seq, seq args) { return ^^{ (\(args)) * 4 }; }
}

consteval decorator_result same(info) { return keep(); }
@same export int m1();
// expected-no-diagnostics

//--- bad.cppm
module;
#include <meta>
export module bad;
consteval std::meta::decorator_result same(std::meta::info) { return std::meta::keep(); }
export @same int m2();     // expected-error {{a decorator stands before 'export', not after it}}

//--- use.cpp
import m;
#include <vector>
static_assert(show!(1) == 2);
static_assert(twice!(3) == 6);
static_assert(N::thrice!(3) == 9 && four!(3) == 12);
std::vector<int> v{7};
int f = first!(v);
int h = hidden!(1);        // expected-error {{there is no macro 'hidden!'}}
int n = not_exported!();   // expected-error {{there is no macro 'not_exported!'}}
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: rm -rf %t
// RUN: split-file %s %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support --precompile -Xclang -verify %t/m.cppm -o %t/m.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support --precompile -Xclang -verify %t/bad.cppm -o %t/bad.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify -fmodule-file=m=%t/m.pcm %t/use.cpp
