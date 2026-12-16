// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify %s
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify %s
// expected-no-diagnostics

// Spec 2.5: brackets built by interpolating one ^^{ } into itself are
// introduced at every level: each copy of a token keeps how its first was
// introduced.
#include <meta>
using seq = std::meta::token_sequence;
consteval seq nest(int n) {
  if (n == 0) return ^^{ 1 };
  return ^^{ { \(nest(n - 1)) } };
}
consteval seq pnest(int n) {
  if (n == 0) return ^^{ 1 };
  return ^^{ ( \(pnest(n - 1)) ) };
}
consteval seq nest_impl(seq, seq) { return ^^{ int a[1][1] = \(nest(2)); }; }
consteval nest!(...) = nest_impl;
consteval seq pnest_impl(seq, seq) { return ^^{ (\(pnest(3))) }; }
consteval pnest!(...) = pnest_impl;
consteval seq qnest_impl(seq, seq) { queue_injection(^^{ int q[1][1] = \(nest(2)); }); return ^^{}; }
consteval qnest!(...) = qnest_impl;
constexpr int f() { nest!() return a[0][0]; }
constexpr int g() { qnest!() return q[0][0]; }
static_assert(f() == 1 && pnest!() == 1 && g() == 1);
