// Converted from gcc/testsuite/g++.dg/token-injection/literal-nested-braces.C by dg2lit.py
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fsyntax-only -verify -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// P3294R2 §4.1 — balanced nested braces are part of the sequence; the outer pair is not

#include <meta>

constexpr auto t1 = ^^{ struct S { int x; void f() { { } } }; };
constexpr auto t2 = ^^{ { } };
constexpr auto t3 = ^^{ };

static_assert(t1 == ^^{ struct S { int x; void f() { { } } }; });
static_assert(t2 != t3);          // t2 holds two tokens, t3 holds none
static_assert(t2 == ^^{{}});
