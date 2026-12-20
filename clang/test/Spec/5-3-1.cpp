// recon/spec/behavior.md 5.3, example 1: add_module_export exports an entity
// of the current module interface, as if it had been declared with export.

// REQUIRES: cxx-stdlib
// DEFINE: %{cc} = %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %{cc} -fsyntax-only -Xclang -verify lib.cppm
// RUN: %{cc} -fsyntax-only -Xclang -verify plain.cpp
// RUN: %{cc} --precompile -DIMPORTED lib.cppm -o lib.pcm
// RUN: %{cc} -fsyntax-only -Xclang -verify -fmodule-file=lib=lib.pcm user.cpp

//--- lib.cppm
// lib.cppm
module;
#include <meta>
#include <vector>
export module lib;
using namespace std::meta;
int internal_fn();
consteval { add_module_export(^^internal_fn); }     // internal_fn is exported from here on
consteval { add_module_export(^^internal_fn); }     // OK: nothing more happens
static_assert(is_exported(^^internal_fn));

#ifndef IMPORTED
namespace { int d(); }
struct S { void f(); };
consteval { add_module_export(^^d); }               // expected-error {{cannot export '(anonymous namespace)::d': it is not a namespace-scope entity of this module}}
consteval { add_module_export(^^S::f); }            // expected-error {{cannot export 'S::f': it is not a namespace-scope entity of this module}}
consteval { add_module_export(^^std::vector); }     // expected-error {{cannot export 'std::vector': it is not a namespace-scope entity of this module}}
// expected-note@*:* 0+ {{}}
#endif

//--- plain.cpp
// plain.cpp   (not a module)
#include <meta>
using namespace std::meta;
int f();
consteval { add_module_export(^^f); }               // expected-error {{cannot export from this translation unit: it is not a module interface unit}}
// expected-note@*:* 0+ {{}}

//--- user.cpp
// expected-no-diagnostics
import lib;
int x = internal_fn();
