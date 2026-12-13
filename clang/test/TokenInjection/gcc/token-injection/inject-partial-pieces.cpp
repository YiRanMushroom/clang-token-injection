// Converted from gcc/testsuite/g++.dg/token-injection/inject-partial-pieces.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// P4380R1 §2 — sequences that are unbalanced in ( ) on their own can be completed later and then injected
// Only braces must balance inside a literal; parentheses and brackets need not.

#include <meta>
#include <gtl/tokens>

constexpr int sum(auto... v) { return (0 + ... + v); }

consteval std::meta::token_sequence call_sum(int n) {
  auto tok = ^^{
    // NB: no close paren yet
    constexpr int total = ::sum(0
  };
  for (int i = 1; i <= n; ++i) {
    tok += ^^{ , \(std::meta::reflect_constant(i)) };
  }
  // now the close paren
  tok += ^^{ ); };
  return tok;
}

consteval { queue_injection(call_sum(4)); }
static_assert(total == 10);

// A mem-initializer-list built piecewise.
struct P {
  int a, b;
  consteval {
    auto inits = gtl::list_builder(^^{ , });
    inits += ^^{ a(1) };
    inits += ^^{ b(2) };
    queue_injection(^^{ constexpr P() : \(inits) { } });
  }
};
static_assert(P().a == 1 && P().b == 2);
