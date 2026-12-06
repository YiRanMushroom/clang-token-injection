// Converted from gcc/testsuite/g++.dg/token-injection/macro-unhygienic.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -fproc-macro %s -o %t
// RUN: %t
// P4380R1 §3.4, project form (raw-token macro) — macros are unhygienic: names in the argument can bind to declarations the macro introduces
// §3.2 calls the paper's typed macros "partially hygienic" because their
// arguments enter as expressions.  PROJECT DESIGN (milestones-r1.md, M4):
// every argument is raw tokens, pasted and looked up inside the expansion, so
// all macros are unhygienic like the paper's `λ` (§3.4).  A macro avoids
// capture only by choosing unlikely names.

#include <meta>

// Evaluates its operand after declaring a local named `sa`.
consteval auto with_sa(std::meta::token_sequence, std::meta::token_sequence e) -> std::meta::token_sequence {
  return ^^{ [&] { int sa = 100; return (\(e)); }() };
} consteval with_sa!(...) = with_sa;

// Names written by the macro are looked up at the invocation, too.
consteval auto use_helper(std::meta::token_sequence, std::meta::token_sequence) -> std::meta::token_sequence { return ^^{ helper() }; } consteval use_helper!(...) = use_helper;

namespace A { constexpr int helper() { return 1; } constexpr int v = use_helper!(); }
namespace B { constexpr int helper() { return 2; } constexpr int v = use_helper!(); }
static_assert(A::v == 1 && B::v == 2);

int main() {
  int sa = 1;
  int other = 2;
  if (with_sa!(other * 2) != 4) __builtin_abort();
  // `sa` in the argument finds the macro's local, not main's: 200, not 2.
  if (with_sa!(sa * 2) != 200) __builtin_abort();
}
