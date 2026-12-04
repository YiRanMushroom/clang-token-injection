// Converted from gcc/testsuite/g++.dg/token-injection/inject-queue-ns-timing.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// P4380R1 §4.1 — queue_injection(ns, ts) is queued, not immediate: nothing is injected until the consteval block finishes
// DECISION NEEDED: when queued injections take effect, and the relative order of the two overloads
// P3294R2's namespace_inject was immediate; P4380R1 replaces it with an
// overload of queue_injection and says nothing about timing.  Assumed: both
// overloads append to one queue, which is flushed in queue order when the
// enclosing consteval block finishes.

#include <meta>

namespace N {}

consteval int count_variables(std::meta::info ns) {
  int n = 0;
  for (auto m : members_of(ns, std::meta::access_context::unchecked()))
    if (is_variable(m)) ++n;
  return n;
}

consteval {
  if (count_variables(^^N) != 0) throw "unexpected member";
  queue_injection(^^N, ^^{ constexpr int a = 1; });
  if (count_variables(^^N) != 0) throw "injected before the block finished";
  // A later entry of the queue sees the earlier one once both are injected.
  queue_injection(^^N, ^^{ constexpr int b = a + 1; });
  for (int i = 0; i < 3; ++i)
    queue_injection(^^N, ^^{ constexpr int \(std::meta::id("v", i)) = b + \(std::meta::reflect_constant(i)); });
  if (count_variables(^^N) != 0) throw "injected before the block finished";
}

consteval {
  if (count_variables(^^N) != 5) throw "not injected at the end of the previous block";
}

static_assert(N::a == 1 && N::b == 2 && N::v0 == 2 && N::v2 == 4);

// The two overloads interleave in queue order: each entry needs the one before.
namespace M {}
consteval {
  queue_injection(^^{ constexpr int g0 = 1; });              // current context: ::
  queue_injection(^^M, ^^{ constexpr int m1 = ::g0 + 1; });
  queue_injection(^^{ constexpr int g2 = M::m1 + 1; });
  queue_injection(^^M, ^^{ constexpr int m3 = ::g2 + 1; });
}
static_assert(M::m3 == 4);
