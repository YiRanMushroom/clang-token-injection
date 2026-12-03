// Converted from gcc/testsuite/g++.dg/token-injection/concat-tokens.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// P3294R2 §4.3 — \tokens splices one sequence into another, yielding all tokens of both

#include <meta>

constexpr auto t1 = ^^{ c =  };
constexpr auto t2 = ^^{ a + b; };
constexpr auto t3 = ^^{ \tokens(t1) \tokens(t2) };
static_assert(t3 == ^^{ c = a + b; });

// Concatenation inside a constant evaluation.
consteval std::meta::token_sequence cat(std::meta::token_sequence x, std::meta::token_sequence y) {
  return ^^{ \tokens(x) \tokens(y) };
}
static_assert(cat(t1, t2) == t3);
static_assert(cat(cat(^^{ a }, ^^{ b }), ^^{ c }) == cat(^^{ a }, cat(^^{ b }, ^^{ c })));

consteval std::meta::token_sequence repeat(std::meta::token_sequence x, int n) {
  std::meta::token_sequence r = ^^{ };
  for (int i = 0; i < n; ++i)
    r = ^^{ \tokens(r) \tokens(x) };
  return r;
}
static_assert(repeat(^^{ x , }, 3) == ^^{ x , x , x , });
