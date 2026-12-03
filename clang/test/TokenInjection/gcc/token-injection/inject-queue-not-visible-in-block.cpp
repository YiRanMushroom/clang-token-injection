// Converted from gcc/testsuite/g++.dg/token-injection/inject-queue-not-visible-in-block.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// P4380R1 §4.1 — a name declared by queued tokens cannot be used later in the same consteval block
// DECISION NEEDED: when queued injections take effect
// The block's body is parsed in full before it is evaluated, so this holds
// under any flush time the project could pick; the test records that queued
// tokens are never visible to the code that queues them.

#include <meta>

consteval {
  queue_injection(^^{ constexpr int injected_value = 1; });
  int copy = injected_value;   // expected-error {{}}
}
