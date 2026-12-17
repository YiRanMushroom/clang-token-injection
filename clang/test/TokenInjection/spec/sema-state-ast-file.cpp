// REQUIRES: cxx-stdlib
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -include body.h use.cpp
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -x c++-header body.h -o body.pch
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -include-pch body.pch use.cpp
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -x c++-header -include-pch body.pch chain.h -o chain.pch
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -include-pch chain.pch -DCHAIN use.cpp

// What the front end keeps for later in a translation unit is the same when
// the earlier part comes from a PCH (found looking for D1/A2's cause): a
// static block added to a namespace reopened after one (its hidden name is
// not taken again), a 3.10 macro and an operator macro declared in one, and
// the tokens of a replacement, for a token decorator brought in later (15.3).

//--- body.h
#pragma once
#include <meta>
using namespace std::meta;
using seq = token_sequence;
struct S { int v; };
consteval seq plus_impl(seq, seq) { return ^^{ 42 }; }
consteval operator+(S, S) = plus_impl;
consteval seq three(seq, seq) { return ^^{ 3 }; }
consteval THREE(...) = three;
namespace ns { inline int hits = 0; static { ++hits; } }
consteval decorator_result rep(info) { return replace(^^{ int v = 2; }); }
@rep int v = 1;

//--- chain.h
#pragma once
namespace ns { static { ++hits; } }

//--- use.cpp
// expected-no-diagnostics
#include "body.h"
#ifdef CHAIN
#include "chain.h"
#endif
static_assert(S{1} + S{2} == 42);
static_assert(THREE == 3);
namespace ns { static { ++hits; } }
namespace probe {}
consteval decorator_result show(token_sequence d) {
  queue_injection(^^probe, d);
  return keep();
}
consteval { queue_meta_function(^^v, ^^show); }
static_assert(sizeof(probe::v) == sizeof(int));
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify -include body.h use.cpp
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -x c++-header body.h -o body.pch
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify -include-pch body.pch use.cpp
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -x c++-header -include-pch body.pch chain.h -o chain.pch
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify -include-pch chain.pch -DCHAIN use.cpp
