// Converted from gcc/testsuite/g++.dg/token-injection/inject-simple-example-queue-only.C by dg2lit.py
// XFAIL: *
// clang: needs entity tokens that designate their entity where injected tokens are parsed (T1-ENTITY).
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection %s -o %t
// RUN: %t
// P4380R1 §4.1 — introductory example with the one-argument queue_injection only (example from P3294R2 §4.4)
// (the two-overload form is queue-ns-paper-example.C)

#include <meta>
#include <string_view>

consteval auto f(std::meta::info r, int val, std::string_view name) {
  return ^^{ constexpr \(r) \(std::meta::id(name)) = \(val); };
}

constexpr auto r = f(^^int, 42, "x");

namespace N {
  consteval {
    queue_injection(r);
    // injected after the declaration above (queue order)
    queue_injection(^^{ static_assert(N::x == 42); });
  }
}

int main() {
  return N::x != 42;
}
