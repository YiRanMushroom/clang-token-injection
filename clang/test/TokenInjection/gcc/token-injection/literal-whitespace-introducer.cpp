// Converted from gcc/testsuite/g++.dg/token-injection/literal-whitespace-introducer.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// P3294R2 §4.1 — the introducer is the two tokens `^^` and `{`; whitespace between them is allowed
// DECIDED (see IMPLEMENTATION_NOTES.md): the paper only ever writes them adjacent.

#include <meta>

constexpr auto t1 = ^^{ a };
constexpr auto t2 = ^^ { a };
constexpr auto t3 = ^^
  {
    a
  };
static_assert(t1 == t2);
static_assert(t1 == t3);
