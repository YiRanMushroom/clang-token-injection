// What decorators did to specializations that an AST file formed is kept: an
// importer (PCH, module) does not run them again (spec 12.4: once for each
// specialization), and what they gave stays (set_body, a replaced type, an
// alias template specialization's replacement). A friend's annotations are
// given once (12.4, 10.1), and a late on_derived reaches classes of the AST
// file (8.1, 15.3).

// REQUIRES: cxx-stdlib
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -fsyntax-only -Xclang -verify -include body.h use.cpp
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -x c++-header body.h -o body.pch
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -fsyntax-only -Xclang -verify -include-pch body.pch use.cpp
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators --precompile m.cppm -o m.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -fsyntax-only -Xclang -verify -fmodule-file=m=m.pcm -DMOD use.cpp

//--- body.h
#include <meta>
#include <type_traits>
using namespace std::meta;
// A function template: define_outside once.
consteval decorator_result d(info) { return define_outside(^^{ int ran_for_tf = 1; }); }
template <class T> @d int tf(T) { return 1; }
inline int use_tf() { return tf(1); }
// A variable template.
consteval decorator_result dv(info) { return define_outside(^^{ int ran_var = 1; }); }
template <class T> @dv T var = T();
inline int use_var() { return var<int>; }
// An alias template, replaced.
consteval decorator_result rep(info a) { return replace(^^{ using \(a) = long; int ran_alias = 1; }); }
template <class T> @rep using A = T;
inline A<int> in_header = 0;
// set_body on a specialization whose body the importer instantiates.
consteval decorator_result sb(info f) { set_body(f, ^^{ { return 42; } }); return keep(); }
template <class T> @sb constexpr int body(T) { return 1; }
inline int use_body() { return body(1); }
// A variable template specialization replaced with another type.
consteval decorator_result rv(info v) { return replace(^^{ constexpr long \(v) = 7; }); }
template <class T> @rv constexpr T rvar = T();
inline auto use_rvar() { return rvar<int>; }
// A friend that is one entity: its annotation once.
consteval decorator_result tag(info e) { annotate(e, reflect_constant(7)); return keep(); }
template <class T> struct H { @tag friend void g3(); };
inline H<int> ha;
void g3();
// A class derived in the AST file, for an on_derived attached later.
struct Base { };
struct D1 : Base { };
consteval void reg(info d) { queue_injection(^^{ constexpr int \(id("reg_", identifier_of(d))) = 1; }); }
consteval decorator_result root(info) { return on_derived(^^reg); }

//--- m.cppm
module;
#include "body.h"
export module m;
export using ::tf;
export using ::use_tf;
export using ::var;
export using ::use_var;
export using ::ran_for_tf;
export using ::ran_var;
export using ::A;
export using ::ran_alias;
export using ::in_header;
export using ::body;
export using ::use_body;
export using ::rvar;
export using ::use_rvar;
export using ::H;
export using ::ha;
export using ::g3;
export using ::Base;
export using ::D1;
export using ::reg;
export using ::root;

//--- use.cpp
// expected-no-diagnostics
#ifdef MOD
import m;
#include <meta>
#include <type_traits>
#endif
int t = tf(1) + ran_for_tf + var<int> + ran_var + ran_alias;
static_assert(sizeof(A<int>) == sizeof(long));
static_assert(body(1) == 42);
static_assert(std::is_same_v<decltype(rvar<int>), const long>);
static_assert(rvar<int> == 7);
H<char> hb;
void g3();
static_assert(std::meta::annotations_of(^^g3).size() == 1);
consteval { std::meta::queue_meta_function(^^Base, ^^root); }
int x = reg_D1;
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators -fsyntax-only -Xclang -verify -include body.h use.cpp
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators -x c++-header body.h -o body.pch
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators -fsyntax-only -Xclang -verify -include-pch body.pch use.cpp
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators --precompile m.cppm -o m.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators -fsyntax-only -Xclang -verify -fmodule-file=m=m.pcm -DMOD use.cpp
