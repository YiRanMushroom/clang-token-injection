// Converted from gcc/testsuite/g++.dg/token-injection/interp-value.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// \( ) takes no plain values (user decision 2026-12-04, IMPLEMENTATION_NOTES
// "Interpolation takes no plain values"): a value is inserted as the
// reflection of a constant, \(std::meta::reflect_constant(v)), which is one
// entity token.

#include <meta>
#include <string_view>

using std::meta::reflect_constant;

consteval std::meta::token_sequence lit_int(int v) { return ^^{ int x = \(reflect_constant(v)); }; }
consteval std::meta::token_sequence lit_str(std::string_view s) { return ^^{ auto s = \(std::meta::str_lit(s)); }; }
consteval std::meta::token_sequence lit_info(std::meta::info r) { return ^^{ \(r) v; }; }

// Equal reflections give equal tokens.
static_assert(lit_int(1) == lit_int(1));
static_assert(lit_int(1) != lit_int(2));
static_assert(lit_str("a") == lit_str("a"));
static_assert(lit_str("a") != lit_str("b"));
static_assert(lit_info(^^int) == lit_info(^^int));
static_assert(lit_info(^^int) != lit_info(^^long));

// The interpolator is one token no matter how the value is spelled.
constexpr int k = 3;
static_assert(^^{ \(reflect_constant(k)) } == ^^{ \(reflect_constant(1 + 2)) });

// Other types.
static_assert(^^{ \(reflect_constant(true)) \(reflect_constant('c')) \(reflect_constant(42ull)) }
	      == ^^{ \(reflect_constant(true)) \(reflect_constant('c')) \(reflect_constant(42ull)) });
static_assert(^^{ \(reflect_constant(1)) } != ^^{ \(reflect_constant(1u)) });
