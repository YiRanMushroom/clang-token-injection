// recon/spec/behavior.md 5.1, example 1: what is exported can be used by an
// importer, after the import: a class completed by a decorator, a token
// sequence, a macro, a decorator.

// REQUIRES: cxx-stdlib
// DEFINE: %{cc} = %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %{cc} --precompile lib.cppm -o lib.pcm
// RUN: %{cc} -fsyntax-only -Xclang -verify -fmodule-file=lib=lib.pcm user.cpp

//--- lib.cppm
// lib.cppm
module;
#include <meta>
export module lib;
using namespace std::meta;
using seq = token_sequence;
consteval seq show_int(seq, seq a) { return ^^{ constexpr int shown = \(a) }; }

consteval decorator_result with_id(info c) { return add_members(^^{ int id = 0; }); }
@with_id export struct Widget { };          // Widget is completed here, with the member id

export constexpr seq greeting = ^^{ "hello" };
export consteval show!(int) = show_int;     // a macro (section 3.8)
export consteval decorator_result traced(info f);
consteval decorator_result traced(info f) { return keep(); }

//--- user.cpp
// user.cpp
using namespace std::meta;
Widget early;                               // expected-error {{unknown type name 'Widget'}}
import lib;
Widget w;  int i = w.id;                    // OK: importers see the completed class: added members, bases,
                                            //   annotations
const char* g = (consteval { queue_injection(greeting); });   // OK: an exported token sequence
show!(1);                                   // OK: an exported macro
@traced void f();                           // OK: an exported decorator
static_assert(shown == 1);
