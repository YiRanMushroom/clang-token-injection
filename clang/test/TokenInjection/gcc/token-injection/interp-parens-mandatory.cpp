// Converted from gcc/testsuite/g++.dg/token-injection/interp-parens-mandatory.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// P3294R2 §4.2 — parentheses are mandatory on every interpolator; a stray backslash is an error

#include <meta>

constexpr int x = 1;
constexpr auto ts = ^^{ a };

constexpr auto t1 = ^^{ \x };          // expected-error {{}}
// clang: two errors, '\( )' of the int x and the stray '\'.
constexpr auto t2 = ^^{ \ (x) \ };     // expected-error 2 {{}}
constexpr auto t3 = ^^{ \id };         // expected-error {{}}
constexpr auto t4 = ^^{ \tokens ts };  // expected-error {{}}
constexpr auto t5 = ^^{ \unknown(x) }; // expected-error {{}}
// clang: the lexer warns about the \u that starts no universal character name.
// expected-warning@-2 {{no following hex digits}}
