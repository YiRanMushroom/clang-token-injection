// Converted from gcc/testsuite/g++.dg/token-injection/literal-empty.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// P3294R2 §4.1/§4.2 — the empty token sequence is valid and is the identity for \tokens

#include <meta>

constexpr auto e1 = ^^{ };
constexpr auto e2 = ^^{};
constexpr auto e3 = ^^{ /* only a comment */ };
static_assert(e1 == e2);
static_assert(e1 == e3);

constexpr auto a = ^^{ a };
static_assert(^^{ \tokens(e1) \tokens(a) \tokens(e1) } == a);
static_assert(^^{ \tokens(e1) } == e1);
static_assert(a != e1);
