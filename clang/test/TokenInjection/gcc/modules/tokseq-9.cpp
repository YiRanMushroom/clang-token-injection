// Converted from gcc/testsuite/g++.dg/modules/tokseq-9_a.C, tokseq-9_b.C, tokseq-9_c.C by dg2lit.py
// XFAIL: *
// clang: needs replace and the token reflection functions across modules (T4-REPLACE, T7-REC, T6-DEC).
// REQUIRES: cxx-stdlib-run
// RUN: rm -rf %t
// RUN: split-file --leading-lines %s %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass -Xclang -ftoken-reflections --precompile -Xclang -verify %t/tokseq-9_a.cppm -o %t/other9.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass -Xclang -ftoken-reflections -fmodule-file=other9=%t/other9.pcm --precompile -Xclang -verify %t/tokseq-9_b.cppm -o %t/m_imp.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass -Xclang -ftoken-reflections -c %t/other9.pcm -o %t/other9.o
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass -Xclang -ftoken-reflections -c %t/m_imp.pcm -o %t/m_imp.o
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass -Xclang -ftoken-reflections -fmodule-file=other9=%t/other9.pcm -fmodule-file=m_imp=%t/m_imp.pcm %t/tokseq-9_c.cpp %t/other9.o %t/m_imp.o -o %t/tokseq-9_c.out
// RUN: %t/tokseq-9_c.out

//--- tokseq-9_a.cppm
// expected-no-diagnostics
//
// A namespace-scope function replaced by its own decorator in a module
// interface whose name is also bound by an imported module (a binding
// vector): the declaration is taken out of this translation unit's slot.

export module other9;
// dg2lit: was { dg-module-cmi other9 }
export int twice(double) { return 1; }

//--- tokseq-9_b.cppm
// expected-no-diagnostics
//

module;
#include <meta>
export module m_imp;
// dg2lit: was { dg-module-cmi m_imp }
export import other9;
using namespace std::meta;
consteval decorator_result widen(info f) {
  token_sequence body = body_tokens_of(function_body_of(f));
  return replace(^^{ long \id(identifier_of(f)) (long x) \tokens(body) });
}
export @widen int twice(int x) { return 2 * x; }

//--- tokseq-9_c.cpp
//
//

import m_imp;
int main() { return twice(21L) == 42 && twice(1.0) == 1 ? 0 : 1; }
