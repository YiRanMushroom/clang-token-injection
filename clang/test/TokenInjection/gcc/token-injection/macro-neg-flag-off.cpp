// Converted from gcc/testsuite/g++.dg/token-injection/macro-neg-flag-off.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// P4380R1 §3, project form (raw-token macro) — the `name!(...)` syntax is only recognised with -fproc-macro
// PROJECT DESIGN (milestones-r1.md, M4): only the invocation sugar needs
// the flag.  The function it would call is ordinary C++ over token sequences
// and compiles with -ftoken-injection alone.

#include <meta>

consteval auto identity(std::meta::token_sequence, std::meta::token_sequence arg) -> std::meta::token_sequence { return arg; }

// Fine without the flag: calling it as a function, and the tokens of an
// invocation inside a literal.
static_assert(identity(^^{ }, ^^{ 1 }) == ^^{ 1 });
constexpr auto ok = ^^{ identity!(1) };
static_assert(ok.size() == 5);

constexpr int a = identity!(1);           // expected-error {{}}
constexpr int b = identity![1];           // expected-error {{}}
constexpr int c = identity!{1};           // expected-error {{}}

void f() {
  identity!(int x = 1;);                  // expected-error {{}}
}
