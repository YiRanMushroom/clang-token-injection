// Token reflections of declarations of an imported module: the module file
// keeps the recorded tokens and the parts of its declarations.

// REQUIRES: cxx-stdlib
// RUN: rm -rf %t
// RUN: split-file %s %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -ftoken-reflections --precompile %t/m.cppm -o %t/m.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -ftoken-reflections -fsyntax-only -fmodule-file=m=%t/m.pcm -Xclang -verify %t/main.cpp

// With a global module fragment whose declarations are not all written.
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -ftoken-reflections --precompile %t/g.cppm -o %t/g.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -ftoken-reflections -fsyntax-only -fmodule-file=g=%t/g.pcm -Xclang -verify %t/gmain.cpp

//--- m.cppm
export module m;
export int scale(int x, int by = 4) { return x * by; }
export struct S {
  int v = 7;
  int get() { return v; }
};

//--- main.cpp
// expected-no-diagnostics
#include <meta>
import m;
using namespace std::meta;
static_assert(default_argument_of(parameters_of(^^scale)[1]) == ^^{ 4 });
static_assert(body_tokens_of(function_body_of(^^scale)) == ^^{ { return x * by; } });
static_assert(default_initializer_of(^^S::v) == ^^{ 7 });
static_assert(body_tokens_of(function_body_of(^^S::get)) == ^^{ { return v; } });

//--- g.cppm
module;
#include <meta>
export module g;
export int twice(int x, int by = 2) { return x * by; }

//--- gmain.cpp
// expected-no-diagnostics
#include <meta>
import g;
using namespace std::meta;
static_assert(default_argument_of(parameters_of(^^twice)[1]) == ^^{ 2 });
static_assert(body_tokens_of(function_body_of(^^twice)) == ^^{ { return x * by; } });
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: rm -rf %t
// RUN: split-file %s %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -ftoken-reflections --precompile %t/m.cppm -o %t/m.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -ftoken-reflections -fsyntax-only -fmodule-file=m=%t/m.pcm -Xclang -verify %t/main.cpp
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -ftoken-reflections --precompile %t/g.cppm -o %t/g.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -ftoken-reflections -fsyntax-only -fmodule-file=g=%t/g.pcm -Xclang -verify %t/gmain.cpp
