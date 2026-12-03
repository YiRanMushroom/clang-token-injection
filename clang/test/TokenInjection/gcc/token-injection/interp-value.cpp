// Converted from gcc/testsuite/g++.dg/token-injection/interp-value.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// P3294R2 §4.2 — \(e) evaluates e and yields a pseudo-literal token holding the value
// (plan §3.1: integers, std::string_view and std::meta::token_sequence are supported)

#include <meta>
#include <string_view>

consteval std::meta::token_sequence lit_int(int v) { return ^^{ int x = \(v); }; }
consteval std::meta::token_sequence lit_str(std::string_view s) { return ^^{ auto s = \(s); }; }
consteval std::meta::token_sequence lit_info(std::meta::info r) { return ^^{ [:\(r):] v; }; }

// DECIDED (see IMPLEMENTATION_NOTES.md): the paper does not define equality for pseudo-literal
// tokens.  These asserts assume "same type and same value => equal".
static_assert(lit_int(1) == lit_int(1));
static_assert(lit_int(1) != lit_int(2));
static_assert(lit_str("a") == lit_str("a"));
static_assert(lit_str("a") != lit_str("b"));
static_assert(lit_info(^^int) == lit_info(^^int));
static_assert(lit_info(^^int) != lit_info(^^long));

// The interpolator is one token no matter how e is spelled.
constexpr int k = 3;
static_assert(^^{ \(k) } == ^^{ \(1 + 2) });
static_assert(^^{ \(k) } == ^^{ \((k)) });

// Other integer types.
static_assert(^^{ \(true) \('c') \(42ull) \(-7) } == ^^{ \(true) \('c') \(42ull) \(-7) });
