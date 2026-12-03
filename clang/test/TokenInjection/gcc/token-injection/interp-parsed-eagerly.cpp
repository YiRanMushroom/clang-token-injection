// Converted from gcc/testsuite/g++.dg/token-injection/interp-parsed-eagerly.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// P3294R2 §4.2 — the expression inside an interpolator is parsed (and names in it looked up)
// where the literal is written, unlike the surrounding tokens

#include <meta>

consteval std::meta::token_sequence ok() {
  return ^^{ undeclared_a + undeclared_b };          // fine: plain tokens
}

consteval std::meta::token_sequence bad1() {
  return ^^{ int x = \(undeclared_name); };          // expected-error {{}}
}

consteval std::meta::token_sequence bad2() {
  return ^^{ \tokens(also_undeclared) };             // expected-error {{}}
}

consteval std::meta::token_sequence bad3() {
  return ^^{ \(1 +) };                               // expected-error {{}}
}
