// Converted from gcc/testsuite/g++.dg/token-reflections/flag-implies.C by dg2lit.py
// XFAIL: *
// clang: needs the token reflection functions (T7-REC).
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -ftoken-reflections -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// project extension X1 — -ftoken-reflections implies -ftoken-injection and -freflection

#include <meta>

#ifndef __cpp_impl_token_reflections
#error "no __cpp_impl_token_reflections"
#endif
#ifndef __cpp_impl_token_injection
#error "no __cpp_impl_token_injection"
#endif
#ifndef __cpp_impl_reflection
#error "no __cpp_impl_reflection"
#endif

int f() { return 1; }
static_assert(body_tokens_of(function_body_of(^^f)) == ^^{ { return 1; } });
