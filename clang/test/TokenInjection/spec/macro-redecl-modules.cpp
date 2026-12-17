// REQUIRES: cxx-stdlib
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection --precompile -Xclang -verify m.cppm -o m.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -fmodule-file=m=m.pcm t.cpp

// Spec 3.4: a second declaration of a macro with the same parameters is an
// error. A header read again after an import whose global module fragment
// has it declares the same macro once more: one entity of the global module,
// merged as functions are (import gtl; then #include <meta>).

//--- mac.h
#ifndef MAC_H
#define MAC_H
#include <meta>
consteval std::meta::token_sequence one_impl(std::meta::token_sequence,
                                             std::meta::token_sequence) {
  return ^^{ 1 };
}
consteval one!(...) = one_impl;
#endif

//--- m.cppm
// expected-no-diagnostics
module;
#include "mac.h"
export module m;
export extern "C++" {
inline int use_m = one!();
}

//--- t.cpp
import m;
#include "mac.h"
static_assert(one!() == 1);
// Still an error in the same translation unit.
consteval one!(...) = one_impl; // expected-error {{macro 'one!' is already declared with the same parameters}}
// expected-note@mac.h:8 {{previous declaration is here}}
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support --precompile -Xclang -verify m.cppm -o m.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify -fmodule-file=m=m.pcm t.cpp
