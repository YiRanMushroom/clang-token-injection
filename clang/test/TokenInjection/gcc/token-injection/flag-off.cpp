// Converted from gcc/testsuite/g++.dg/token-injection/flag-off.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// plan §3.1 — without -ftoken-injection, `^^{` is not a token sequence literal

#include <meta>

constexpr auto t = ^^{ a + b };  // expected-error {{}}
