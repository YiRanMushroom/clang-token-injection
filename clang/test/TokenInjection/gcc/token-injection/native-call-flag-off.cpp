// Converted from gcc/testsuite/g++.dg/token-injection/native-call-flag-off.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// X4: std::meta::native_call needs -fnative-call or -fnative-macro-lib=

#include <meta>

std::meta::native_result f (const char *);

constexpr auto t = std::meta::native_call (^^f, ^^{ a b }); // expected-error {{is only available with}}
