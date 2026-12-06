// Converted from gcc/testsuite/g++.dg/token-injection/interp-id-basic.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// P3294R2 §4.2/§4.6 — \(std::meta::id(e...)) concatenates strings and integers into one identifier token

#include <meta>
#include <string_view>
using namespace std::literals;

static_assert(^^{ \(std::meta::id("hello"sv)) } == ^^{ hello });
static_assert(^^{ \(std::meta::id("hello"sv, 1)) } == ^^{ hello1 });
static_assert(^^{ \(std::meta::id("_"sv, 0)) } == ^^{ _0 });
static_assert(^^{ \(std::meta::id("a"sv, 1, "b"sv, 22, "_c"sv)) } == ^^{ a1b22_c });
static_assert(^^{ \(std::meta::id("x"sv, 007)) } == ^^{ x7 });     // the value, not the spelling

consteval std::meta::token_sequence getter_name(std::string_view name) {
  return ^^{ \(std::meta::id("get_"sv, name)) };
}
static_assert(getter_name("x") == ^^{ get_x });
static_assert(getter_name("author") == ^^{ get_author });

// One identifier, not a string literal and not several tokens.
static_assert(^^{ \(std::meta::id("ab"sv)) } != ^^{ "ab" });
static_assert(^^{ \(std::meta::id("a"sv, "b"sv)) } != ^^{ a b });
