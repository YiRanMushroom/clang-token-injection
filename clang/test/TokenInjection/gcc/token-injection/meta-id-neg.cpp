// Converted from gcc/testsuite/g++.dg/token-injection/meta-id-neg.C by dg2lit.py
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fsyntax-only -verify -verify-ignore-unexpected=note %s
// std::meta::id and std::meta::str_lit reject pieces that are not strings
// or integers, and results that are not identifiers.  The errors point at
// the call, not into <meta>.

#include <meta>
using namespace std::meta;

constexpr auto a = id (1, "x");		// expected-error {{the first argument must be a string}}
constexpr auto b = id ("a b");		// expected-error {{'a b' is not a valid identifier}}
constexpr auto c = id ("int");		// expected-error {{'int' is not a valid identifier}}
constexpr auto d = id ();		// expected-error {{'' is not a valid identifier}}
constexpr auto e = id ("1x");		// expected-error {{not a valid identifier}}
constexpr auto f = id ("x", -1);	// expected-error {{'x-1' is not a valid identifier}}
constexpr auto g = id ("x", ^^int);	// expected-error {{arguments must be strings or integers}}
constexpr auto h = str_lit (nullptr);	// expected-error {{cannot become a token}}
constexpr auto i = str_lit (L"wide");	// expected-error {{only ordinary and UTF-8 strings}}
