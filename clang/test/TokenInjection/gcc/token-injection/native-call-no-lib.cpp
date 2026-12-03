// Converted from gcc/testsuite/g++.dg/token-injection/native-call-no-lib.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -fnative-call -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// X4: std::meta::native_call without a library; -fnative-call implies
// -ftoken-injection

#include <meta>

std::meta::native_result f (const char *);

constexpr auto t = std::meta::native_call (^^f, ^^{ a b }); // expected-error {{no native macro library is loaded}}

// The declaration alone is fine, and so is a call that is never evaluated.
consteval std::meta::token_sequence
g ()
{
  return std::meta::native_call (^^f, ^^{ });
}
