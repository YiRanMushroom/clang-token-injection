// Converted from gcc/testsuite/g++.dg/token-injection/stray-backslash2.C by dg2lit.py
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fsyntax-only -verify -verify-ignore-unexpected=note %s
// With -ftoken-injection a backslash outside of a token sequence literal
// is diagnosed as before, including after a literal has ended.

#include <meta>

constexpr auto t = ^^{ { \(1) } \(2) };
constexpr int y = \ 3;		// expected-error {{stray '\' in program}}
int f () { return \ 4; }	// expected-error {{stray '\' in program}}
