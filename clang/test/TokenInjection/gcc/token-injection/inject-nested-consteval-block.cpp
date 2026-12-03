// Converted from gcc/testsuite/g++.dg/token-injection/inject-nested-consteval-block.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// P4380R1 §4.1 — injected tokens that themselves contain a consteval block which queues more
// DECISION NEEDED: nested injection order and re-entrancy
// The paper is silent.  Assumed: the inner block is evaluated when the parser
// reaches it inside the injected tokens, and its own queue is drained right
// after it, before the rest of the outer injected tokens.

#include <meta>

struct S {
  consteval {
    queue_injection(^^{
      static constexpr int a = 1;
      consteval { queue_injection(^^{ static constexpr int b = a + 1; }); }
      static constexpr int c = b + 1;
    });
  }
};
static_assert(S::c == 3);
