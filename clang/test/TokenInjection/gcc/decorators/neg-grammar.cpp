// Converted from gcc/testsuite/g++.dg/decorators/neg-grammar.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -fdecorators -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// Decorator grammar: forms that must be parenthesized.

#include <meta>

using result = std::meta::decorator_result;
namespace ns { consteval result same(std::meta::info p) { return std::meta::keep(); } }
struct Holder { static consteval result b(std::meta::info p) { return std::meta::keep(); } };
constexpr Holder a{};
consteval result same(std::meta::info p) { return std::meta::keep(); }
consteval auto f() { return same; }
struct T { };

@a.b int x1; // expected-error {{invalid decorator}}
@same + 1 int x2; // expected-error {{invalid decorator}} expected-note {{a decorator is a name, possibly qualified and with template arguments, followed by at most one call or one braced-init-list}}
@f()() int x3; // expected-error {{invalid decorator}} expected-note {{a decorator is a name}}
@ns::same ::T x4(); // expected-error {{'::' after the decorator continues its qualified name, which does not name anything}}
@1 int x5; // expected-error {{expected a name or '(' after '@'}}
struct D { consteval result operator()(std::meta::info p) const { return std::meta::keep(); } };
@D{}{} int x6; // expected-error {{invalid decorator}}
@D{}() int x7; // expected-error {{invalid decorator}}
@f(){} int x8; // expected-error {{invalid decorator}}
@(a.b) int ok1;
@(D{}) int ok4;
@(f()) int ok2;
@(ns::same) ::T ok3();
