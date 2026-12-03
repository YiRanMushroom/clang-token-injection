// Converted from gcc/testsuite/g++.dg/token-injection/interp-value-bad-type.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// plan §3.1 — \(e) accepts only integers, std::string_view and std::meta::token_sequence in this project
// (the paper puts no explicit limit on the type of e)

#include <meta>

struct P { int a, b; };

// clang: one error, the constexpr variable's (its initializer is manifestly
// constant-evaluated, so the consteval call is not an immediate invocation of
// its own).
constexpr auto t1 = ^^{ \(P{1, 2}) };   // expected-error {{}}
// Floating-point values are accepted, beyond what the plan asks for.
static_assert(^^{ \(1.5) } == ^^{ \(1.5) });
constexpr auto t3 = ^^{ \(nullptr) };   // expected-error {{}}

void f();
constexpr auto t4 = ^^{ \(f()) };       // expected-error {{}}
