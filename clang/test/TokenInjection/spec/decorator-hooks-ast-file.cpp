// FIX-HOOKS-SERIALIZE: what waits for a specialization or a derived class
// that a translation unit using the AST file forms survives a PCH, a chained
// PCH, a module and a module that re-exports it: on_substitution (12.3),
// on_instantiation (8.1, also attached later, 15.3), on_derived (9.4), the
// members of a member template decorated before its head whose class the AST
// file instantiated (12.5), template code from queue_meta_function (15.3).
// on_substitution does not run again for a specialization the AST file
// formed. What lives in the template itself (decorators after the head,
// member decorators, consteval blocks, dependent macro calls) is checked too.

// REQUIRES: cxx-stdlib
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -fsyntax-only -Xclang -verify text.cpp
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -x c++-header hooks.h -o hooks.pch
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -fsyntax-only -Xclang -verify -include-pch hooks.pch use.cpp
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -x c++-header -include-pch hooks.pch chain.h -o chain.pch
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -fsyntax-only -Xclang -verify -include-pch chain.pch -DCHAIN use.cpp
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators --precompile hooks.cppm -o hooks.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -fsyntax-only -Xclang -verify -fmodule-file=hooks=hooks.pcm use-mod.cpp
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -fmodule-file=hooks=hooks.pcm --precompile chain.cppm -o chain.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -fsyntax-only -Xclang -verify -fmodule-file=hooks=hooks.pcm -fmodule-file=chain=chain.pcm -DCHAIN use-mod.cpp

//--- body.h
using namespace std::meta;
// 1. on_substitution
consteval void subst_fn(info spec) {
  queue_injection(^^{ constexpr bool \(id("subst_", display_string_of(template_arguments_of(spec)[0]))) = true; });
}
consteval decorator_result substd(info) { return on_substitution(^^subst_fn); }
@substd template <class T> struct Sub { };
// 2. on_instantiation
consteval decorator_result inst_fn(info) { return add_members(^^{ static constexpr bool inst_ran = true; }); }
consteval decorator_result instd(info) { return on_instantiation(^^inst_fn); }
@instd template <class T> struct Inst { };
// 3. on_derived
consteval decorator_result reg(info) { return add_members(^^{ static constexpr bool registered = true; }); }
consteval decorator_result root(info) { return on_derived(^^reg); }
@root struct Base { };
// 4. a decorator after the template-head
consteval decorator_result addm(info) { return add_members(^^{ static constexpr bool added = true; }); }
template <class T> @addm struct After { };
// 5. a member decorator
consteval decorator_result note(info m) { annotate(m, reflect_constant(7)); return keep(); }
template <class T> struct Mem { @note static constexpr int x = 1; };
// 6. a plain consteval block in a template
template <class T> struct Blk { consteval { queue_injection(^^{ static constexpr int sz = sizeof(T); }); } };
// 7. a dependent macro call
consteval token_sequence twice_impl(token_sequence, token_sequence a) { return ^^{ (\(a)) * 2 }; }
consteval twice!(...) = twice_impl;  // raw: expanded at the definition (P3294 bb3efe0)
template <class T> constexpr T tw(T t) { return twice!(t); }
// 8. a decorator before the head of a member class template (12.5)
template <class T> struct Outer { @addm template <class U> struct MT { }; };
// 8b. the same, with Outer2<int> instantiated here: its member template waits
template <class T> struct Outer2 { @addm template <class U> struct MT { }; };
template struct Outer2<int>;
// 1b. on_substitution for a specialization formed in the AST file: not again
Sub<char> *pc;
// 9. template code added to a class template by queue_meta_function (15.3)
template <class T> struct QT { };
consteval decorator_result qadd(info) { return add_members(^^{ static constexpr int q = 9; }); }
consteval { queue_meta_function(^^QT, ^^qadd); }
// 10. on_substitution of an alias template, run in the AST file for one specialization
template <class T> struct Plain { };
template <class T> using Al = Plain<T>;
consteval void al_fn(info) { queue_injection(^^{ constexpr int al_runs = 1; }); }
consteval decorator_result ald(info) { return on_substitution(^^al_fn); }
consteval { queue_meta_function(^^Al, ^^ald); }
Al<int> *pa;
// 11. an interpolated constant in member template code
consteval decorator_result addk(info) { return add_members(^^{ static constexpr int k = \(reflect_constant(sizeof(int) * 3)); }); }
template <class T> struct Outer3 { @addk template <class U> struct MT { }; };
template struct Outer3<int>;
// 12. on_instantiation attached by a metafunction applied later (15.3)
template <class T> struct LI { };
consteval decorator_result li_fn(info) { return add_members(^^{ static constexpr bool li_ran = true; }); }
consteval decorator_result lid(info) { return on_instantiation(^^li_fn); }
consteval { queue_meta_function(^^LI, ^^lid); }

//--- hooks.h
#include <meta>
#include "body.h"

//--- chain.h
template <class T> struct Sub3 : Base { };

//--- hooks.cppm
module;
#include <meta>
export module hooks;
export {
#include "body.h"
}

//--- chain.cppm
module;
#include <meta>
export module chain;
export import hooks;
export template <class T> struct Sub3 : Base { };

//--- uses.h
Sub<long> *p;
static_assert(subst_long, "1 on_substitution");
static_assert(Inst<int>::inst_ran, "2 on_instantiation");
struct Der : Base { };
static_assert(Der::registered, "3 on_derived");
static_assert(After<int>::added, "4 after-head");
static_assert(annotations_of(^^Mem<int>::x).size() == 1, "5 member decorator");
static_assert(Blk<long>::sz == sizeof(long), "6 consteval block");
static_assert(tw(3) == 6, "7 dependent macro call");
static_assert(Outer<int>::MT<long>::added, "8 member template before head");

static_assert(Outer2<int>::MT<long>::added, "8b member template, class instantiated in the AST file");

#ifndef MOD
static_assert(subst_char, "1b formed in the AST file");
#endif
Sub<char> *pc2;

static_assert(QT<int>::q == 9, "9 queue_meta_function template code");
Al<int> *pa2;
#ifndef MOD
static_assert(al_runs == 1, "10 alias specialization formed in the AST file");
#endif
static_assert(Outer3<int>::MT<char>::k == 3 * sizeof(int), "11 interpolated constant");
static_assert(LI<int>::li_ran, "12 limited on_instantiation");
#ifdef CHAIN
static_assert(Sub3<int>::registered, "3b on_derived through the chained file");
#endif

//--- text.cpp
// expected-no-diagnostics
#include "hooks.h"
#include "uses.h"

//--- use.cpp
// expected-no-diagnostics
#include "uses.h"

//--- use-mod.cpp
// expected-no-diagnostics
#ifdef CHAIN
import chain;
#else
import hooks;
#endif
#include <meta>
// What on_substitution injected into the module is not exported.
#define MOD
#include "uses.h"
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators -fsyntax-only -Xclang -verify text.cpp
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators -x c++-header hooks.h -o hooks.pch
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators -fsyntax-only -Xclang -verify -include-pch hooks.pch use.cpp
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators -x c++-header -include-pch hooks.pch chain.h -o chain.pch
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators -fsyntax-only -Xclang -verify -include-pch chain.pch -DCHAIN use.cpp
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators --precompile hooks.cppm -o hooks.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators -fsyntax-only -Xclang -verify -fmodule-file=hooks=hooks.pcm use-mod.cpp
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators -fmodule-file=hooks=hooks.pcm --precompile chain.cppm -o chain.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators -fsyntax-only -Xclang -verify -fmodule-file=hooks=hooks.pcm -fmodule-file=chain=chain.pcm -DCHAIN use-mod.cpp
