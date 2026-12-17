// REQUIRES: cxx-stdlib
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -include body.h use.cpp
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -x c++-header body.h -o body.pch
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -include-pch body.pch use.cpp
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection --precompile m.cppm -o m.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -fmodule-file=m=m.pcm -DMOD use.cpp

// Path matrix (user direction 2026-12-14): consteval blocks that inject in
// place, into a namespace, in a class, in a function and in a class template
// (once per specialization, the specialization formed in the file), and
// is_well_formed, with the header read as text, from a PCH and from a module.

//--- body.h
#pragma once
#ifndef EXPORT
#define EXPORT
#include <meta>
#endif
EXPORT namespace ir {
using namespace std::meta;
namespace target {}
consteval { queue_injection(^^{ constexpr int in_place = 1; }); }
consteval { queue_injection(^^target, ^^{ constexpr int into_ns = 2; }); }
struct C {
  consteval { queue_injection(^^{ static constexpr int member = 3; }); }
};
constexpr int in_function() {
  consteval { queue_injection(^^{ int local = 4; }); }
  return local;
}
template <class T> struct Box {
  consteval { queue_injection(^^{ static constexpr int size = sizeof(T); }); }
};
consteval {
  queue_injection(^^{ constexpr bool well_formed = \(reflect_constant(
                    is_well_formed(^^{ constexpr int probe = 5; }))); });
}
constexpr int header_sum = in_place + target::into_ns + C::member + Box<char>::size;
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
using namespace ir;
static_assert(in_place == 1 && target::into_ns == 2 && C::member == 3);
static_assert(in_function() == 4);
static_assert(Box<long>::size == sizeof(long) && Box<char>::size == 1);
static_assert(well_formed);
static_assert(header_sum == 7);
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify -include body.h use.cpp
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -x c++-header body.h -o body.pch
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify -include-pch body.pch use.cpp
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support --precompile m.cppm -o m.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify -fmodule-file=m=m.pcm -DMOD use.cpp
