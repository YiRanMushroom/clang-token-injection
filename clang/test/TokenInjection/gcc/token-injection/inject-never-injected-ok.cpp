// Converted from gcc/testsuite/g++.dg/token-injection/inject-never-injected-ok.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// P4380R1 §2 — a token sequence that is never injected is never parsed or checked

#include <meta>

consteval void maybe(bool b, std::meta::token_sequence good, std::meta::token_sequence bad) {
  queue_injection(b ? good : bad);
}

struct S {
  consteval {
    maybe(true, ^^{ int ok; }, ^^{ this is not C++ at all ( });
  }
};
static_assert(sizeof(S) == sizeof(int));
