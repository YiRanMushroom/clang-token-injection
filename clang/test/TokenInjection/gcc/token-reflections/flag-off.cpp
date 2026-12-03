// Converted from gcc/testsuite/g++.dg/token-reflections/flag-off.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// project extension X1 — the token-reflection functions exist only with -ftoken-reflections

#include <meta>

#ifdef __cpp_impl_token_reflections
#error "macro defined without the flag"
#endif

int f(int a = 1) { return a; }
struct S { int m = 1; S() : m(2) {} };

constexpr auto t1 = function_body_of(^^f);                              // expected-error {{}}
constexpr auto t2 = default_argument_of(parameters_of(^^f)[0]);         // expected-error {{}}
constexpr auto t3 = default_initializer_of(^^S::m);                     // expected-error {{}}
constexpr auto t4 = std::meta::member_initializers_of(^^S);             // expected-error {{}}
constexpr auto t5 = std::meta::body_tokens_of(^^f);                     // expected-error {{}}
// clang: typo correction to is_function_type adds the error of evaluating it.
constexpr auto t6 = std::meta::is_function_body(^^f);                   // expected-error 2 {{}}
