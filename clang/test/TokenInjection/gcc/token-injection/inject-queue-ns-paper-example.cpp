// Converted from gcc/testsuite/g++.dg/token-injection/inject-queue-ns-paper-example.C by dg2lit.py
// XFAIL: *
// clang: needs entity tokens that designate their entity where injected tokens are parsed (T1-ENTITY).
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection %s -o %t
// RUN: %t
// P4380R1 §4.1 — introductory example using both queue_injection overloads (example from P3294R2 §4.4)
// DECISION NEEDED: relative order of the two queue_injection overloads
// P3294R2 queued the static_assert first and then called the immediate
// namespace_inject, so the assert saw N::x.  With both calls queued that
// order would inject the assert before the declaration.  Assumed: one queue,
// flushed in queue order; the example is restated with the declaration
// queued first.

#include <meta>
#include <string_view>

consteval auto f(std::meta::info r, int val, std::string_view name) {
  return ^^{ constexpr \(r) \(std::meta::id(name)) = \(val); };
}

constexpr auto r = f(^^int, 42, "x");

namespace N {}

consteval {
  // this declaration will be injected into ::N when the block finishes
  queue_injection(^^N, r);

  // this static assertion is injected after it, into the global namespace
  queue_injection(^^{ static_assert(N::x == 42); });
}

static_assert(parent_of(^^N::x) == ^^N);

int main() {
  return N::x != 42;
}
