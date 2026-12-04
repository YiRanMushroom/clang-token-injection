// Converted from gcc/testsuite/g++.dg/token-injection/inject-string-no-concat.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// P4380R1 §2 — adjacent string-literal tokens in an injected sequence
// DECIDED (differs from the paper): they are concatenated when the injected
// tokens are parsed, wherever they came from.  The paper concatenates before
// capture (phase 6) and never afterwards, so its second case below is an
// error.  GCC concatenates in the parser, a literal captures "abc" "def" as
// two tokens (M2), and the first case below has to work; the parser cannot
// tell the two cases apart.  See IMPLEMENTATION_NOTES.md, M3.

#include <meta>
#include <string_view>

using namespace std::literals;

// Written next to each other in one literal.
consteval { queue_injection(^^{ constexpr const char* ok = "abc" "def"; }); }
static_assert(ok[3] == 'd');
static_assert(^^{ "abc" "def" }.size() == 2);

// Brought together by interpolation: an error in the paper, joined here.
constexpr auto abc = ^^{ "abc" };
constexpr auto def = ^^{ "def" };
constexpr auto two = ^^{ constexpr const char* joined2 = \(abc) \(def); };
static_assert(two.size() == 9);
consteval { queue_injection(two); }
static_assert(joined2 == "abcdef"sv);

// By +=, and with string value tokens.
consteval {
  std::meta::token_sequence ts = ^^{ constexpr const char* joined3 = "a" };
  ts += ^^{ "b" };
  ts += std::meta::str_lit("c", 1);
  ts += ^^{ \(std::meta::str_lit("d"sv)); };
  queue_injection(ts);
}
static_assert(joined3 == "abc1d"sv);

// str_lit is the way to build one string literal token from pieces (§2.2).
consteval {
  queue_injection(^^{ constexpr const char* joined = \(std::meta::str_lit("abc", "def")); });
}
static_assert(joined[3] == 'd');
