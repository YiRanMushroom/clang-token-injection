// define_outside without a namespace: the declarations follow the entity, in
// the export block it stands in (spec 9.2), so an importer sees them; for a
// nested class, after the outermost class. A decorated declaration with
// export written on it is followed by declarations that are not exported.

// REQUIRES: cxx-stdlib
// RUN: rm -rf %t
// RUN: split-file %s %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators --precompile %t/m.cppm -o %t/m.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -fsyntax-only -fmodule-file=m=%t/m.pcm -Xclang -verify -Xclang -verify-ignore-unexpected=note %t/main.cpp

//--- m.cppm
module;
#include <meta>
export module m;
export consteval std::meta::decorator_result outside(std::meta::info c) {
  return std::meta::define_outside(^^{ int \(std::meta::id("make_", std::meta::identifier_of(c)))() { return 1; } });
}
export {
  @outside struct A { };
  struct Outer {
    @outside struct In { };
  };
}
@outside export struct B { };
extern "C++" {
  @outside struct C { };
}
static_assert(std::meta::is_exported(^^make_A));
static_assert(std::meta::is_exported(^^make_In));
static_assert(!std::meta::is_exported(^^make_B));
static_assert(!std::meta::is_exported(^^make_C));

//--- main.cpp
import m;
int a = make_A() + make_In();
int b = make_B(); // expected-error {{undeclared identifier}}
int c = make_C(); // expected-error {{must be imported from module}}
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: rm -rf %t
// RUN: split-file %s %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators --precompile %t/m.cppm -o %t/m.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators -fsyntax-only -fmodule-file=m=%t/m.pcm -Xclang -verify -Xclang -verify-ignore-unexpected=note %t/main.cpp
