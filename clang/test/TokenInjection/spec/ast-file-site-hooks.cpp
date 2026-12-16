// REQUIRES: cxx-stdlib
// RUN: rm -rf %t && split-file %s %t
// DEFINE: %{cc} = %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -fexperimental-macro-support
// RUN: %{cc} -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %t/main.cpp
// RUN: %{cc} -x c++-header %t/hooks.h -o %t/hooks.pch
// RUN: %{cc} -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note -include-pch %t/hooks.pch %t/main-pch.cpp
// RUN: %{cc} --precompile %t/hk.cppm -o %t/hk.pcm
// RUN: %{cc} -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note -fmodule-file=hk=%t/hk.pcm %t/usemod.cpp
//
// SWEEP-STUDY-BUGS (siblings of FIX-SM-ORDER-AST-SITES and
// FIX-CLANGD-ONDERIVED-LOCATIONS): tokens inserted here at a site in a
// header, a PCH or a module, by an on_instantiation hook, an
// on_substitution hook, a macro template read for each specialization, a
// member's set_body in a class template and on_derived through a class
// template base. The candidates of the ambiguous calls (one declared here,
// one a hook injected) are sorted by location.

//--- hooks.h
#pragma once
#include <meta>
using namespace std::meta;
// C1: on_instantiation, from a decorator of a class template.
consteval void inst_hook(info c) {
  queue_injection(c, ^^{ static constexpr int from_inst = 1; });
  queue_injection(^^::, ^^{ void f1(long); });
}
consteval decorator_result on_inst(info) { return on_instantiation(^^inst_hook); }
@on_inst template <class T> struct W { T t; };
// C2: on_substitution.
consteval void subst_hook(info) { queue_injection(^^::, ^^{ void f2(long); }); }
consteval decorator_result on_sub(info) { return on_substitution(^^subst_hook); }
@on_sub template <class T> struct Sb { T t; };
// C3: a macro template read for each specialization (option mode).
template <class U> consteval token_sequence fld_impl(token_sequence, token_sequence) {
  return ^^{ static constexpr \(^^U) from_macro = 3; };
}
template <class U> consteval fld!(...) = fld_impl<U>;
template <class T> struct M { fld<T>!() };
// C4: set_body by a member's decorator, in a class template.
consteval decorator_result body(info f) { set_body(f, ^^{ { return 4; } }); return keep(); }
template <class T> struct Sbd { @body constexpr int get() const; };
// C5: on_derived through a class template base.
consteval decorator_result gen(info) {
  return add_members(^^{ static constexpr P5 origin() { return { 0, 0 }; } });
}
struct P5 { int x, y; };
consteval decorator_result root(info r) { return gen(r).with_next(on_derived(^^gen)); }
@root template <class T> struct RootT { };
//--- main.cpp
#include "hooks.h"
void f1(int); // expected-note {{candidate function}}
void f2(int); // expected-note {{candidate function}}
W<int> w{1};
Sb<int> sb{2};
static_assert(W<int>::from_inst == 1);
void g() { f1(0u); f2(0u); } // expected-error {{call to 'f1' is ambiguous}} expected-error {{call to 'f2' is ambiguous}}
M<int> m;
static_assert(M<int>::from_macro == 3);
static_assert(Sbd<int>{}.get() == 4);
struct DD : RootT<int> { };
static_assert(DD::origin().x == 0);
//--- main-pch.cpp

void f1(int); // expected-note {{candidate function}}
void f2(int); // expected-note {{candidate function}}
W<int> w{1};
Sb<int> sb{2};
static_assert(W<int>::from_inst == 1);
void g() { f1(0u); f2(0u); } // expected-error {{call to 'f1' is ambiguous}} expected-error {{call to 'f2' is ambiguous}}
M<int> m;
static_assert(M<int>::from_macro == 3);
static_assert(Sbd<int>{}.get() == 4);
struct DD : RootT<int> { };
static_assert(DD::origin().x == 0);
//--- hk.cppm
module;
#include <meta>
export module hk;
export {
using namespace std::meta;
// C1: on_instantiation, from a decorator of a class template.
consteval void inst_hook(info c) {
  queue_injection(c, ^^{ static constexpr int from_inst = 1; });
  queue_injection(^^::, ^^{ void f1(long); });
}
consteval decorator_result on_inst(info) { return on_instantiation(^^inst_hook); }
@on_inst template <class T> struct W { T t; };
// C2: on_substitution.
consteval void subst_hook(info) { queue_injection(^^::, ^^{ void f2(long); }); }
consteval decorator_result on_sub(info) { return on_substitution(^^subst_hook); }
@on_sub template <class T> struct Sb { T t; };
// C3: a macro template read for each specialization (option mode).
template <class U> consteval token_sequence fld_impl(token_sequence, token_sequence) {
  return ^^{ static constexpr \(^^U) from_macro = 3; };
}
template <class U> consteval fld!(...) = fld_impl<U>;
template <class T> struct M { fld<T>!() };
// C4: set_body by a member's decorator, in a class template.
consteval decorator_result body(info f) { set_body(f, ^^{ { return 4; } }); return keep(); }
template <class T> struct Sbd { @body constexpr int get() const; };
// C5: on_derived through a class template base.
consteval decorator_result gen(info) {
  return add_members(^^{ static constexpr P5 origin() { return { 0, 0 }; } });
}
struct P5 { int x, y; };
consteval decorator_result root(info r) { return gen(r).with_next(on_derived(^^gen)); }
@root template <class T> struct RootT { };
}
//--- usemod.cpp
import hk;
using namespace std::meta;
void f1(int); // expected-note {{candidate function}}
void f2(int); // expected-note {{candidate function}}
W<int> w{1};
Sb<int> sb{2};
static_assert(W<int>::from_inst == 1);
void g() { f1(0u); f2(0u); } // expected-error {{call to 'f1' is ambiguous}} expected-error {{call to 'f2' is ambiguous}}
M<int> m;
static_assert(M<int>::from_macro == 3);
static_assert(Sbd<int>{}.get() == 4);
struct DD : RootT<int> { };
static_assert(DD::origin().x == 0);
