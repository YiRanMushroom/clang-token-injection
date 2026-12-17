// REQUIRES: cxx-stdlib
// RUN: rm -rf %t
// RUN: split-file %s %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection --precompile %t/m.cppm -o %t/m.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -fmodule-file=m=%t/m.pcm %t/use.cpp
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -x c++-header %t/h.h -o %t/h.pch
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -include-pch %t/h.pch %t/use-pch.cpp
//
// FIX-SM-ORDER-AST-SITES: a template from a module or a PCH whose consteval
// block runs at an instantiation here inserts tokens located at the block
// (spec 0.3a), in the AST file. They are ordered with this file's code where
// they were inserted: the candidates of an ambiguous call, one declared here
// and one the block injected, are sorted by location (this crashed with
// "Unsortable locations found"). The injected candidate is still at the block.

//--- m.cppm
module;
#include <meta>
export module m;
export template <class T> constexpr int inject_f() {
  consteval { std::meta::queue_injection(^^::, ^^{ void f(long); }); }
  return 0;
}

//--- use.cpp
import m;
void f(int); // expected-note {{candidate function}}
int i = inject_f<int>();
void g() { f(0u); } // expected-error {{call to 'f' is ambiguous}}
// expected-note@m.cppm:5 {{candidate function}}
// expected-note@m.cppm:5 {{in token sequence injected here}}

//--- h.h
#include <meta>
template <class T> constexpr int inject_f() {
  consteval { std::meta::queue_injection(^^::, ^^{ void f(long); }); }
  return 0;
}

//--- use-pch.cpp
void f(int); // expected-note {{candidate function}}
int i = inject_f<int>();
void g() { f(0u); } // expected-error {{call to 'f' is ambiguous}}
// expected-note@h.h:3 {{candidate function}}
// expected-note@h.h:3 {{in token sequence injected here}}
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: rm -rf %t
// RUN: split-file %s %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support --precompile %t/m.cppm -o %t/m.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify -fmodule-file=m=%t/m.pcm %t/use.cpp
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -x c++-header %t/h.h -o %t/h.pch
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify -include-pch %t/h.pch %t/use-pch.cpp
