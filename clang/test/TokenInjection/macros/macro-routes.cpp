// REQUIRES: cxx-stdlib
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -include body.h use.cpp
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -x c++-header body.h -o body.pch
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -include-pch body.pch use.cpp
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection --precompile m.cppm -o m.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -fmodule-file=m=m.pcm -DMOD use.cpp

// Path matrix (user direction 2026-12-14): each kind of macro (plain, with a
// receiver, an operator, without '!'), called in the file, from an inline
// function and from a function template of the header that the file
// instantiates, with the header read as text, from a PCH and from a module.

//--- body.h
#pragma once
#ifndef EXPORT
#define EXPORT
#include <meta>
#endif
EXPORT namespace mr {
using seq = std::meta::token_sequence;
consteval seq twice_impl(seq, seq a) { return ^^{ (2 * (\(a))) }; }
consteval seq len_impl(seq r, seq) { return ^^{ (\(r)).n }; }
consteval seq plus_impl(seq a, seq b) { return ^^{ ((\(a)).n + (\(b)).n + 100) }; }
consteval seq one_impl(seq, seq) { return ^^{ 1 }; }
struct V { int n; };
consteval twice!(int) = twice_impl;
consteval len!(this const V&) = len_impl;
consteval operator+(V, V) = plus_impl;
consteval ONE(...) = one_impl;
constexpr int header_use() { return twice!(3) + V{4}.len!() + (V{1} + V{2}) + ONE; }
template <class T> constexpr int template_use(T t) {
  return twice!(5) + V{6}.len!() + (V{1} + V{t}) + ONE;
}
}

//--- m.cppm
module;
#include <meta>
export module m;
#define EXPORT export
#include "body.h"

//--- use.cpp
// expected-no-diagnostics
#ifdef MOD
#include <meta>
import m;
#else
#include "body.h"
#endif
using namespace mr;
static_assert(twice!(7) == 14);
static_assert(V{8}.len!() == 8);
static_assert(V{1} + V{2} == 103);
static_assert(ONE == 1);
static_assert(header_use() == 6 + 4 + 103 + 1);
static_assert(template_use(2) == 10 + 6 + 103 + 1);
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify -include body.h use.cpp
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -x c++-header body.h -o body.pch
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify -include-pch body.pch use.cpp
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support --precompile m.cppm -o m.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify -fmodule-file=m=m.pcm -DMOD use.cpp
