// recon/spec/behavior.md 3.1, example 5: tokens the implementation queues itself come before the returned ones.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify %s

// expected-no-diagnostics
#include <meta>
using seq = std::meta::token_sequence;
using namespace std::meta;

consteval seq two_parts_impl(seq, seq) {
  queue_injection(^^{ 1 + });
  return ^^{ 2 };
}
consteval two_parts!(...) = two_parts_impl;

// Changed for the check: constexpr.
constexpr int y = two_parts!();    // reads as:  int y = 1 + 2;
static_assert(y == 3);

// Added: an order that the value depends on (1 + 2 == 2 + 1).
consteval seq order_impl(seq, seq) {
  queue_injection(^^{ 7 - });
  return ^^{ 2 };
}
consteval order!(...) = order_impl;
static_assert(order!() == 5);
