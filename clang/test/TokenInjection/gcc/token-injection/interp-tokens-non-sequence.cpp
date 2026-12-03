// Converted from gcc/testsuite/g++.dg/token-injection/interp-tokens-non-sequence.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// P3294R2 §4.2 — the operand of \tokens must be (convertible to) a token sequence

#include <meta>

constexpr auto t1 = ^^{ \tokens(^^int) };              // expected-error {{}}
constexpr auto t2 = ^^{ \tokens(42) };                 // expected-error {{}}
constexpr auto t3 = ^^{ \tokens(std::meta::info{}) };  // expected-error {{}}
constexpr auto t4 = ^^{ \tokens() };                   // expected-error {{}}
constexpr auto t5 = ^^{ \tokens(^^{ a }, ^^{ b }) };   // expected-error {{}}
