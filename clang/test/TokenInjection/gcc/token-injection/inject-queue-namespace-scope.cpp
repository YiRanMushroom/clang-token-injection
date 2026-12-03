// Converted from gcc/testsuite/g++.dg/token-injection/inject-queue-namespace-scope.C by dg2lit.py
// XFAIL: *
// clang: needs entity tokens that designate their entity where injected tokens are parsed (T1-ENTITY).
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// P4380R1 §4.1 — queue_injection(ts) from a namespace-scope consteval block injects at namespace scope

#include <meta>
#include <string_view>

consteval auto decl(std::meta::info r, int val, std::string_view name) {
  return ^^{ constexpr \(r) \(std::meta::id(name)) = \(val); };
}

consteval {
  queue_injection(decl(^^int, 42, "x"));
}
static_assert(x == 42);
static_assert(^^x == ^^::x);

namespace N {
  consteval {
    queue_injection(decl(^^long, 7, "y"));
    queue_injection(^^{ constexpr int twice(int v) { return 2 * v; } });
  }
  static_assert(y == 7);
}
static_assert(N::y == 7);
static_assert(N::twice(N::y) == 14);
static_assert(parent_of(^^N::y) == ^^N);
