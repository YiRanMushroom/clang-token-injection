// Converted from gcc/testsuite/g++.dg/token-injection/meta-id-neg.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// std::meta::id and std::meta::str_lit reject pieces that are not strings
// or integers, and results that are not identifiers.  The errors point at
// the call, not into <meta>.

#include <meta>
using namespace std::meta;

// clang: a failed precondition is the error of the constant expression (the
// initializer of the constexpr variable); the reason is a note.
constexpr auto a = id (1, "x");		// expected-error {{must be initialized by a constant expression}} expected-note@*:* {{the first argument must be a string}}
constexpr auto b = id ("a b");		// expected-error {{must be initialized by a constant expression}} expected-note@*:* {{'a b' is not a valid identifier}}
constexpr auto c = id ("int");		// expected-error {{must be initialized by a constant expression}} expected-note@*:* {{'int' is not a valid identifier}}
constexpr auto d = id ();		// expected-error {{must be initialized by a constant expression}} expected-note@*:* {{'' is not a valid identifier}}
constexpr auto e = id ("1x");		// expected-error {{must be initialized by a constant expression}} expected-note@*:* {{not a valid identifier}}
constexpr auto f = id ("x", -1);	// expected-error {{must be initialized by a constant expression}} expected-note@*:* {{'x-1' is not a valid identifier}}
constexpr auto g = id ("x", ^^int);	// expected-error {{must be initialized by a constant expression}} expected-note@*:* {{arguments must be strings or integers}}
constexpr auto h = str_lit (nullptr);	// expected-error {{must be initialized by a constant expression}} expected-note@*:* {{cannot become a token}}
constexpr auto i = str_lit (L"wide");	// expected-error {{must be initialized by a constant expression}} expected-note@*:* {{only ordinary and UTF-8 strings}}
