// Converted from gcc/testsuite/g++.dg/token-injection/seq-leading-interp-space.C by dg2lit.py
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fsyntax-only -verify -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// A literal that starts with an interpolation spaces the inserted tokens like the interpolator, also when the result is appended to later (the append-in-place path of the token store must not lose it)

#include <meta>
#include <string_view>

using seq = std::meta::token_sequence;

consteval std::string_view str(seq s) { return display_string_of(s); }

consteval seq params()
{
  seq s = ^^{ f ( };
  s += ^^{ \(^^int) a , };
  s += ^^{ \(^^long) b ) };
  return s;
}
static_assert(str(params()) == "f ( ^^int a , ^^long int b )");

// s = ^^{ \(s) ... } in a loop still appends.
consteval seq many(int n)
{
  seq s = ^^{x};
  for (int i = 0; i < n; ++i)
    s = ^^{ \(s) , y };
  return s;
}
static_assert(str(many(2)) == "x , y , y");
