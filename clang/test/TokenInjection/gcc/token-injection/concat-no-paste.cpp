// Converted from gcc/testsuite/g++.dg/token-injection/concat-no-paste.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// P3294R2 §4.3 — concatenation keeps token identity; adjacent tokens are never pasted

#include <meta>

constexpr auto t1 = ^^{ abc };
constexpr auto t2 = ^^{ def };
constexpr auto t3 = ^^{ \tokens(t1) \tokens(t2) };
static_assert(t3 != ^^{ abcdef });
static_assert(t3 == ^^{ abc def });

// Same for punctuators and numbers.
constexpr auto gt = ^^{ > };
static_assert(^^{ \tokens(gt) \tokens(gt) } != ^^{ >> });
static_assert(^^{ \tokens(gt) \tokens(gt) } == ^^{ > > });
constexpr auto one = ^^{ 1 };
static_assert(^^{ \tokens(one) \tokens(one) } != ^^{ 11 });
// No whitespace between the interpolators still means two tokens.
static_assert(^^{ \tokens(t1)\tokens(t2) } == ^^{ abc def });
