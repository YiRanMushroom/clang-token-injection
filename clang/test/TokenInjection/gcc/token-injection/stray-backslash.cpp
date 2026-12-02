// Converted from gcc/testsuite/g++.dg/token-injection/stray-backslash.C by dg2lit.py
// RUN: %clang_cc1 -std=c++26 -freflection -fsyntax-only -verify -verify-ignore-unexpected=note %s
// A backslash is still a stray character without -ftoken-injection.

constexpr int x = 1;
constexpr int y = \(x);		// expected-error {{stray '\' in program}}
constexpr auto z = ^^{ \(x) };	// expected-error {{stray '\' in program}}
// expected-error-re@-1 {{{{(cannot be applied|expected)}}}}
