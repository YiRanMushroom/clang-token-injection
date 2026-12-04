// Converted from gcc/testsuite/g++.dg/token-injection/stray-backslash2.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// With -ftoken-injection a backslash outside of a token sequence literal
// is diagnosed as before, including after a literal has ended.

#include <meta>

constexpr auto t = ^^{ { \(std::meta::reflect_constant(1)) } \(std::meta::reflect_constant(2)) };
// clang: the parser reports the stray '\' (GCC: stray '\' in program).
constexpr int y = \ 3;		// expected-error {{expected expression}}
int f () { return \ 4; }	// expected-error {{expected expression}}
