// Converted from gcc/testsuite/g++.dg/token-injection/native-call-bad-lib.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -fnative-macro-lib=/nonexistent/libx4-no-such.so -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// X4: a library that cannot be loaded is reported at the first call

#include <meta>

std::meta::native_result f (const char *);

constexpr auto t = std::meta::native_call (^^f, ^^{ a b });
// expected-error-re@-1 {{cannot load native macro library: {{.*}}libx4-no-such{{.}}so}}
// expected-error@-2 {{(symbol '_Z1fPKc') is not defined in a library}}
