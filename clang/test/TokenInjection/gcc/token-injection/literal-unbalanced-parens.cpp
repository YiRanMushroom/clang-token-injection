// Converted from gcc/testsuite/g++.dg/token-injection/literal-unbalanced-parens.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// P3294R2 §4.1 — parentheses and square brackets need not be balanced; code need not be meaningful

#include <meta>

constexpr auto t2 = ^^{ a += ( };
constexpr auto t3 = ^^{ ) ] [ ( };
constexpr auto t4 = ^^{ f(1, };
constexpr auto t5 = ^^{ [[ };
constexpr auto t6 = ^^{ < > >> :: -> ... };

static_assert(t2 != t3);
static_assert(t4 == ^^{ f ( 1 , });
