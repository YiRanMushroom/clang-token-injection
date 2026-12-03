// Converted from gcc/testsuite/g++.dg/modules/tokseq-8_a.C, tokseq-8_b.C by dg2lit.py
// XFAIL: *
// clang: needs decorators and the token reflection functions (T4-DEC, T7-REC).
// REQUIRES: cxx-stdlib
// RUN: rm -rf %t
// RUN: split-file --leading-lines %s %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass -Xclang -ftoken-reflections --precompile -Xclang -verify %t/tokseq-8_a.cppm -o %t/sb8.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass -Xclang -ftoken-reflections -fmodule-file=sb8=%t/sb8.pcm -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %t/tokseq-8_b.cpp

//--- tokseq-8_a.cppm
// expected-no-diagnostics
//
// Token reflections of imported entities are not available; a function
// discarded by its own decorator in the module is not visible.

module;
#include <meta>
export module sb8;
// dg2lit: was { dg-module-cmi sb8 }
using namespace std::meta;
consteval decorator_result new_body(info f) { set_body(f, ^^{ { return 42; } }); return keep(); }
consteval decorator_result init7(info v) { set_initializer(v, ^^{ = 7 }); return keep(); }
consteval decorator_result drop(info) { return discard(); }
export @new_body inline int f() { return 1; }
export @init7 constexpr int v = 1;
export @drop int gone(int) { return 0; }

//--- tokseq-8_b.cpp
//
//

#include <meta>
import sb8;
using namespace std::meta;
static_assert(v == 7);
constexpr int bs = body_tokens_of(function_body_of(^^f)).size(); // expected-error {{function has no body written in this translation unit}}
constexpr int is = initializer_tokens_of(^^v).size(); // expected-error {{the initializer is not recorded}}
int g = gone(1); // expected-error {{'gone' was not declared in this scope}}
