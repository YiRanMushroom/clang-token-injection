// REQUIRES: cxx-stdlib
// Token sequences in a precompiled header (clangd builds one for the
// includes at the top of a file, with function bodies skipped): constant
// values holding token sequences, bound tokens among them, are written and
// read back, and literal tokens of a macro defined in the header keep their
// spelling.

// RUN: rm -rf %t
// RUN: split-file %s %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -ftoken-reflections -x c++-header %t/h.h -o %t/h.pch
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -ftoken-reflections -fsyntax-only -include-pch %t/h.pch -Xclang -verify %t/main.cpp
// As clangd builds its preamble:
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -ftoken-reflections -Xclang -skip-function-bodies -x c++-header %t/h.h -o %t/h2.pch
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -ftoken-reflections -fsyntax-only -include-pch %t/h2.pch -Xclang -verify %t/main.cpp

//--- h.h
#include <meta>
#define SEVEN 7
consteval std::meta::token_sequence mk() {
  return ^^{ SEVEN + \(std::meta::reflect_constant(3)) };
}
template <int N> struct Holder { static constexpr int value = N; };
// A constant holding a token sequence with a bound token.
using H = Holder<(mk() == ^^{ 7 + \(std::meta::reflect_constant(3)) }) ? 1 : 2>;
consteval { std::meta::queue_injection(^^{ constexpr int injected = SEVEN; }); }

//--- main.cpp
// expected-no-diagnostics
static_assert(H::value == 1);
static_assert(injected == 7);
static_assert(mk() == ^^{ SEVEN + \(std::meta::reflect_constant(3)) });
static_assert(mk() != ^^{ 7 + \(std::meta::reflect_constant(4)) });
struct S { int m = SEVEN; };
static_assert(std::meta::default_initializer_of(^^S::m) == ^^{ 7 });
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: rm -rf %t
// RUN: split-file %s %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -Xclang -ftoken-reflections -x c++-header %t/h.h -o %t/h.pch
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -Xclang -ftoken-reflections -fsyntax-only -include-pch %t/h.pch -Xclang -verify %t/main.cpp
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -Xclang -ftoken-reflections -Xclang -skip-function-bodies -x c++-header %t/h.h -o %t/h2.pch
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -Xclang -ftoken-reflections -fsyntax-only -include-pch %t/h2.pch -Xclang -verify %t/main.cpp
