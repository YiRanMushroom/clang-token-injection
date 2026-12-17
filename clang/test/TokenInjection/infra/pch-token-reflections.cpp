// Token reflections of declarations in a PCH (clangd's preamble is one): the
// AST file keeps the recorded tokens and the parts of its declarations.

// REQUIRES: cxx-stdlib
// RUN: rm -rf %t
// RUN: split-file %s %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -ftoken-reflections -x c++-header %t/h.h -o %t/h.pch
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -ftoken-reflections -fsyntax-only -include-pch %t/h.pch -Xclang -verify %t/main.cpp
// Without -ftoken-reflections the AST file has no tokens; using it still works.
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -x c++-header %t/h.h -o %t/h2.pch
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -include-pch %t/h2.pch %t/plain.cpp

//--- h.h
#include <meta>
#include <utility>
#define TWICE(x) ((x) + (x))
int compute(int x, int y = 10) { int r = x * y; return TWICE(r) + 1; }
struct D {
  int a = 5;
  int f() { return a; }
};
template <class T> T twice(T t) { return t + t; }

//--- main.cpp
// expected-no-diagnostics
using namespace std::meta;
static_assert(default_argument_of(parameters_of(^^compute)[1]) == ^^{ 10 });
static_assert(body_tokens_of(function_body_of(^^compute)) ==
              ^^{ { int r = x * y; return ((r) + (r)) + 1; } });
static_assert(default_initializer_of(^^D::a) == ^^{ 5 });
static_assert(body_tokens_of(function_body_of(^^D::f)) == ^^{ { return a; } });
static_assert(body_tokens_of(function_body_of(^^twice<int>)) == ^^{ { return t + t; } });
// A function of a header in the PCH.
static_assert(body_tokens_of(function_body_of(^^std::exchange<int, int>)).size() >= 2);
// Tokens of this file still work.
int local(int z = 3) { return z; }
static_assert(default_argument_of(parameters_of(^^local)[0]) == ^^{ 3 });

//--- plain.cpp
int main() { return compute(1) - 21; }
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: rm -rf %t
// RUN: split-file %s %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -ftoken-reflections -x c++-header %t/h.h -o %t/h.pch
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -ftoken-reflections -fsyntax-only -include-pch %t/h.pch -Xclang -verify %t/main.cpp
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -x c++-header %t/h.h -o %t/h2.pch
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -include-pch %t/h2.pch %t/plain.cpp
