// Converted from gcc/testsuite/g++.dg/token-injection/macro-stmt-decl-visible.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -fproc-macro %s -o %t
// RUN: %t
// P4380R1 §3.11, project form (raw-token macro) — declarations introduced by a statement macro are visible to the statements that follow
// The expansion replaces the invocation in the enclosing block (defer! relies
// on this: its `auto _` lives until the end of the caller's scope).
// PROJECT DESIGN (milestones-r1.md, M4): ordinary consteval functions.

#include <meta>

consteval auto declare(std::meta::token_sequence, std::meta::token_sequence v) -> std::meta::token_sequence {
  return ^^{ int injected = \(v); };
} consteval declare!(...) = declare;
consteval auto run(std::meta::token_sequence, std::meta::token_sequence s) -> std::meta::token_sequence {
  return ^^{ \(s); };
} consteval run!(...) = run;

int f() {
  declare!(20);
  injected += 1;
  {
    declare!(100);     // inner scope, shadows
    injected += 1;
  }
  run!(injected *= 2);
  return injected;
}

int main() {
  if (f() != 42) __builtin_abort();
}
