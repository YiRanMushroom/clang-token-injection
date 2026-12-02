// Converted from gcc/testsuite/g++.dg/token-injection/flag-implies-reflection.C by dg2lit.py
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fsyntax-only -verify -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// -ftoken-injection implies -freflection.

#include <meta>

#ifndef __cpp_impl_token_injection
#error "__cpp_impl_token_injection not defined"
#endif
#ifndef __cpp_impl_reflection
#error "__cpp_impl_reflection not defined"
#endif

constexpr std::meta::token_sequence t = ^^{ a };
static_assert (t == ^^{ a });
static_assert (^^int == ^^int);
