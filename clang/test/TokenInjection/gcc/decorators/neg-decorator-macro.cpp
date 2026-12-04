// Converted from gcc/testsuite/g++.dg/decorators/neg-decorator-macro.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -fdecorators -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// Decorator macros: errors.
// dg2lit: was { dg-prune-output "in expansion of macro" }
// dg2lit: was { dg-prune-output "skipping" }

#include <meta>

using seq = std::meta::token_sequence;
using info = std::meta::info;

// clang: the bodies of same and mixed(info) do not matter here; Clang's
// <meta> has no declaration_tokens_of yet (T7-DECLTOKENS).
consteval seq same(info) { return ^^{ }; }

// Decorator macro signatures and other functions in one overload set.
consteval seq mixed(seq, info) { return ^^{ }; }
consteval seq mixed(info) { return ^^{ }; }
@mixed{} int x1; // expected-error {{names decorator macros and other functions}}

// ! after a name that is not a decorator macro.
@same!{} int x2; // expected-error {{is not a decorator macro}}

// An expansion that expands to itself.
// clang: diagnostics in an expansion are reported where the macro is
// written (the expansion location), GCC's in the macro's tokens.
consteval seq again(seq, info) { return ^^{ @again }; }
@again int x3; // expected-error {{decorator macros nested more than 256 deep}}

// An expansion with something else than decorators and attributes.
consteval seq junk(seq, info) { return ^^{ int }; }
@junk int x4; // expected-error {{may contain only decorators and attributes}}

// A void decorator is an error (there are no void decorators).
consteval void v(info) { }
@same @v int x5; // expected-error {{a decorator must return 'std::meta::decorator_result'}}
