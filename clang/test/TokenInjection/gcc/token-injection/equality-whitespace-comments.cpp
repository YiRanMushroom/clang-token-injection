// Converted from gcc/testsuite/g++.dg/token-injection/equality-whitespace-comments.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// P3294R2 §4.3 — whitespace and comments only separate tokens; they do not affect equality

#include <meta>

constexpr auto t1 = ^^{ hello  = /* world */   "world" };
constexpr auto t2 = ^^{ /* again */ hello="world" };
static_assert(t1 == t2);

constexpr auto t3 = ^^{
  hello   // line comment
  =
  "world"
};
static_assert(t1 == t3);
