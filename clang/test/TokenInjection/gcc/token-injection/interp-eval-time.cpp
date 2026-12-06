// Converted from gcc/testsuite/g++.dg/token-injection/interp-eval-time.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// P3294R2 §4.2 — interpolated expressions are evaluated each time the token sequence
// expression is evaluated, and may use non-constant locals of the enclosing constant evaluation

#include <meta>
#include <string_view>
using namespace std::literals;

consteval std::meta::token_sequence numbered() {
  std::meta::token_sequence r = ^^{ };
  for (int i = 0; i < 3; ++i)          // `i` is not a constant expression here
    r = ^^{ \(r) \(std::meta::id("v"sv, i)) };
  return r;
}
static_assert(numbered() == ^^{ v0 v1 v2 });

consteval std::meta::token_sequence twice_evaluated() {
  int n = 0;
  auto a = ^^{ \(std::meta::id("n"sv, n)) };
  ++n;
  auto b = ^^{ \(std::meta::id("n"sv, n)) };
  return ^^{ \(a) \(b) };
}
static_assert(twice_evaluated() == ^^{ n0 n1 });
