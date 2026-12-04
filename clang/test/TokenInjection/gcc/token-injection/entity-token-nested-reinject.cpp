// Converted from gcc/testsuite/g++.dg/token-injection/entity-token-nested-reinject.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// An entity token placed in a nested literal by the outer literal (\^(r))
// becomes [: r :] when the outer tokens are injected; injecting the inner
// literal's tokens later keeps that splice (it is not [: [: r :] :]).

#include <meta>

constexpr int g (int x) { return x + 1; }
constexpr int v = 40;

consteval {
  std::meta::queue_injection (^^{
    consteval std::meta::token_sequence mk () {
      return ^^{ constexpr int r1 = \^(^^g) (1); constexpr int r2 = \^(^^v) + 2; };
    }
    consteval { std::meta::queue_injection (mk ()); }
  });
}
static_assert (r1 == 2);
static_assert (r2 == 42);
