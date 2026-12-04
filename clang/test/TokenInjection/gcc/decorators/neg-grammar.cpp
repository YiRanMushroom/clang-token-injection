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

@a.b int x1; // expected-error {{a decorator is a name, possibly qualified}}
@same + 1 int x2; // expected-error {{a decorator is a name, possibly qualified}}
@f()() int x3; // expected-error {{a decorator is a name, possibly qualified}}
@ns::same ::T x4(); // expected-error-re {{after {{.}}@{{.}}, {{.}}::{{.}} continues the qualified name}}
// expected-note@-1 {{follows a parenthesized decorator}}
@1 int x5; // expected-error {{expected a name or '(' after '@'}}
struct D { consteval result operator()(std::meta::info p) const { return std::meta::keep(); } };
@D{}{} int x6; // expected-error {{a decorator is a name, possibly qualified}}
@D{}() int x7; // expected-error {{a decorator is a name, possibly qualified}}
@f(){} int x8; // expected-error {{a decorator is a name, possibly qualified}}
@(a.b) int ok1;
@(D{}) int ok4;
@(f()) int ok2;
@(ns::same) ::T ok3();
