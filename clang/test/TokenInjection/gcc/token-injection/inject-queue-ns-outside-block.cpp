// Converted from gcc/testsuite/g++.dg/token-injection/inject-queue-ns-outside-block.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// P4380R1 §4.1 — queue_injection(ns, ts) from a constant evaluation that is not a consteval block
// DECISION NEEDED: queue_injection outside a consteval block (and outside a hook)
// The paper does not restrict where either overload may be called.  The
// namespace overload does not need a "current context", so it could be allowed
// anywhere; but it is queued, and the project flushes the queue at the end of
// a consteval block (or hook call).  Assumed: same rule as the one-argument
// overload, i.e. an error (see queue-outside-consteval-block.C).  This also
// matches P2996's rule for side-effecting metafunctions (define_aggregate).

#include <meta>

namespace N {}

consteval int inject_one() {
  queue_injection(^^N, ^^{ constexpr int from_initializer = 1; });   // expected-error-re {{{{.}}queue_injection{{.}} not evaluated from {{.}}consteval{{.}} block}}
  return 0;
}

constexpr int trigger = inject_one();        // error reported at the call above
static_assert(inject_one() == 0);            // expected-error {{}}

// From a consteval block the same helper is fine.
consteval { inject_one(); }
static_assert(N::from_initializer == 1);
