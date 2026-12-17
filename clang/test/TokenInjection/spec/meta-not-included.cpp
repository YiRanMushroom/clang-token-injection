// A program need not include <meta> to call a token sequence macro or to
// write a token sequence literal: what they need of <meta> (the literal's
// type, __interp, queue_injection) is found where it is not visible, here
// from the global module fragment of an imported module, as the type of ^^
// needs no <meta>. The module file is a reduced BMI, which keeps them though
// nothing exported names them.

// REQUIRES: cxx-stdlib
// RUN: rm -rf %t
// RUN: split-file %s %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -c %t/m.cppm -fmodule-output=%t/m.pcm -o %t/m.o
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -fsyntax-only -fmodule-file=m=%t/m.pcm -Xclang -verify %t/main.cpp
// With <meta> included, as before.
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -fsyntax-only -fmodule-file=m=%t/m.pcm -Xclang -verify %t/main-included.cpp

//--- m.cppm
module;
#include <meta>
export module m;
export consteval std::meta::token_sequence twice_impl(std::meta::token_sequence,
                                                      std::meta::token_sequence a) {
  return ^^{ ((\(a)) * 2) };
}
export consteval twice!(...) = twice_impl;
@std::meta::macro
export consteval std::meta::token_sequence make_int(std::meta::token_sequence,
                                                    std::meta::token_sequence a) {
  return ^^{ int \(a) = 7; };
}
export consteval auto seven() { return ^^{ 7 }; }

//--- main.cpp
// expected-no-diagnostics
import m;
int x = twice!(3);
static_assert(twice!(4) == 8);
make_int!(y);
// Literals, interpolations and a macro written here.
using ts = decltype(seven());
consteval ts plus_one(ts, ts a) { return ^^{ (\(a)) + 1 }; }
consteval plus_one!(...) = plus_one;
static_assert(plus_one!(7) == 8);
consteval ts eight() {
  constexpr ts s = seven();
  return ^^{ \(s) + 1 };
}
int main() { return x + y; }

//--- main-included.cpp
// expected-no-diagnostics
#include <meta>
import m;
int x = twice!(3);
make_int!(y);
consteval auto mine() { return ^^{ 2 }; }
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: rm -rf %t
// RUN: split-file %s %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators -c %t/m.cppm -fmodule-output=%t/m.pcm -o %t/m.o
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators -fsyntax-only -fmodule-file=m=%t/m.pcm -Xclang -verify %t/main.cpp
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators -fsyntax-only -fmodule-file=m=%t/m.pcm -Xclang -verify %t/main-included.cpp
