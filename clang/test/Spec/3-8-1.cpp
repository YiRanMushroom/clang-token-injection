// recon/spec/behavior.md 3.8, example 1: a macro is exported by export on its declaration; a decorator stands before export.

// REQUIRES: cxx-stdlib
// RUN: rm -rf %t
// RUN: split-file %s %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   --precompile -Xclang -verify %t/m.cppm -o %t/m.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify -fmodule-file=m=%t/m.pcm %t/use.cpp

//--- m.cppm
// expected-no-diagnostics
module;
#include <meta>
#include <vector>
export module m;
using seq = std::meta::token_sequence;
using namespace std::meta;

// Added: the two implementations.
consteval seq show_int(seq, seq a) { return ^^{ (\(a)) + 100 }; }
template <class T> consteval seq first_impl(seq, seq a) { return ^^{ static_cast<\(^^T)>((\(a)).front()) }; }

export consteval show!(int) = show_int;
export template <class T> consteval first!(std::vector<T>) = first_impl<T>;

@std::meta::macro                    // a decorator stands before `export`
export consteval seq twice(seq, seq args) { return ^^{ (\(args)) * 2 }; }
// the macro twice!(...) is exported too: std::meta::macro asks is_exported (chapter 5)

//--- use.cpp
// expected-no-diagnostics
// Added: an importer that calls the three macros.
#include <type_traits>
#include <vector>
import m;
static_assert(show!(1) == 101);
static_assert(twice!(3) == 6);
constexpr auto first_of() { std::vector<short> v{7}; return first!(v); }
static_assert(first_of() == 7 && std::is_same_v<decltype(first_of()), short>);
