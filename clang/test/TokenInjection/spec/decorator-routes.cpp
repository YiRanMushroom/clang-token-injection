// REQUIRES: cxx-stdlib
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -include body.h use.cpp
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -x c++-header body.h -o body.pch
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -include-pch body.pch use.cpp
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection --precompile m.cppm -o m.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -fmodule-file=m=m.pcm -DMOD use.cpp

// Path matrix (user direction 2026-12-14): the results of decorators on a
// class, a function, a variable and a class template of the header (replace,
// define_outside, add_members, set_body, annotations, a token decorator),
// used in the file, with the header read as text, from a PCH and from a
// module. (Hooks that wait for the file: decorator-hooks-ast-file.cpp.)

//--- body.h
#pragma once
#ifndef EXPORT
#define EXPORT
#include <meta>
#endif
EXPORT namespace dr {
using namespace std::meta;
consteval decorator_result to_long(info) { return replace(^^{ constexpr long rv = 7; }); }
@to_long constexpr int rv = 1;
consteval decorator_result helper(info) { return define_outside(^^{ constexpr int outside = 8; }); }
@helper struct H {};
consteval decorator_result counted(info) { return add_members(^^{ static constexpr int added = 9; }); }
@counted struct A {};
consteval decorator_result ten(info f) { set_body(f, ^^{ { return 10; } }); return keep(); }
@ten constexpr int body() { return 0; }
struct [[=11]] Tagged {};
consteval decorator_result twelve(token_sequence d) { return replace(^^{ static constexpr int tok = 12; \(d) }); }
struct T { @twelve static constexpr int base = 0; };
template <class U> @counted struct Tmpl { U u; };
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
using namespace dr;
static_assert(__is_same(decltype(rv), const long) && rv == 7);
static_assert(outside == 8);
static_assert(A::added == 9);
static_assert(body() == 10);
static_assert([:constant_of(annotations_of(^^Tagged)[0]):] == 11);
static_assert(T::tok == 12 && T::base == 0);
static_assert(Tmpl<int>::added == 9);
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify -include body.h use.cpp
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -x c++-header body.h -o body.pch
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify -include-pch body.pch use.cpp
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support --precompile m.cppm -o m.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify -fmodule-file=m=m.pcm -DMOD use.cpp
