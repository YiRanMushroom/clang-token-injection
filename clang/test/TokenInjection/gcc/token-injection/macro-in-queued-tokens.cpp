// Converted from gcc/testsuite/g++.dg/token-injection/macro-in-queued-tokens.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fproc-macro -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// P4380R1 §3.6, project form (raw-token macro) — macro invocations inside tokens injected by queue_injection
// Injected tokens are parsed like any others, so a macro invocation in them is
// expanded when the parser reaches it (the paper's define_op expansion
// contains `fwd!(l)`).

#include <meta>

consteval auto five(std::meta::token_sequence, std::meta::token_sequence) -> std::meta::token_sequence { return ^^{ 5 }; } consteval five!(...) = five;
consteval auto decl(std::meta::token_sequence, std::meta::token_sequence d) -> std::meta::token_sequence { return ^^{ static constexpr \(d); }; } consteval decl!(...) = decl;

struct S {
  consteval {
    queue_injection(^^{ static constexpr int v = five!(); });   // expression position
    queue_injection(^^{ decl!(int w = v + 1); });               // declaration position
  }
};
static_assert(S::v == 5 && S::w == 6);

// The function is looked up when the injected tokens are parsed, not where the
// literal is written.
consteval auto uses_late() { return ^^{ constexpr int z = late!(); }; }
consteval auto late(std::meta::token_sequence, std::meta::token_sequence) -> std::meta::token_sequence { return ^^{ 9 }; } consteval late!(...) = late;
consteval { queue_injection(uses_late()); }
static_assert(z == 9);
