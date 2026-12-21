// The result of an on_substitution function waits for its specialization's
// instantiation. One still waiting when a PCH is written is not implemented
// yet; a specialization the header instantiates has applied it.

// REQUIRES: cxx-stdlib
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -x c++-header -Xclang -verify waiting.h -o waiting.pch
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -x c++-header -Xclang -verify applied.h -o applied.pch

//--- common.h
#include <meta>
using namespace std::meta;
consteval decorator_result tag(info) {
  return add_members(^^{ static constexpr int tagged = 1; });
}
consteval decorator_result hooks(info) { return on_substitution(^^tag); }
@hooks template <class T> struct Box { T v; };

//--- waiting.h
#include "common.h"
Box<int> *formed; // expected-error {{the result of an 'on_substitution' function waiting in an AST file for its specialization's instantiation is not implemented yet}}

//--- applied.h
// expected-no-diagnostics
#include "common.h"
Box<int> instantiated;
static_assert(Box<int>::tagged == 1);
