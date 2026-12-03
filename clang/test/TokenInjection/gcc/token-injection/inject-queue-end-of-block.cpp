// Converted from gcc/testsuite/g++.dg/token-injection/inject-queue-end-of-block.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// P4380R1 §4.1 — queued tokens are injected when the consteval block finishes, not at the call, and they land where the block stands
// DECISION NEEDED: when queued injections take effect
// The paper names the function "queue_injection ... into the current context"
// and never says when the queue is flushed (P3294R2 said "end of the current
// constant evaluation").  Assumed: when the enclosing consteval block finishes.

#include <meta>

consteval int count_variables(std::meta::info ns) {
  int n = 0;
  for (auto m : members_of(ns, std::meta::access_context::unchecked()))
    if (is_variable(m)) ++n;
  return n;
}

namespace N {
  constexpr int before = 1;
  consteval {
    queue_injection(^^{ constexpr int injected = before + 1; });
    // Nothing has been injected yet.
    if (count_variables(^^N) != 1)
      throw "injection happened too early";
  }
  consteval {
    // The previous block is finished, so its injection is visible here.
    if (count_variables(^^N) != 2)
      throw "injection did not happen at the end of the previous block";
  }
  constexpr int after = injected + 1;
}
static_assert(N::after == 3);

// In a class, the injected member sits between its neighbours.
struct S {
  int before;
  consteval { queue_injection(^^{ int injected; }); }
  int after;
};
constexpr S s{1, 2, 3};
static_assert(s.before == 1 && s.injected == 2 && s.after == 3);
