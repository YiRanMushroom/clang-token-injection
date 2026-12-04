// Converted from gcc/testsuite/g++.dg/token-injection/str-lit.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// P4380R1 §2.2 — std::meta::str_lit(Ts const&...) concatenates its arguments into one string-literal token
// The prose of §2.2 says "returns a token sequence containing a single string
// literal"; the signature there and in §4.1 returns `token`.  The signature
// is followed.

#include <meta>
#include <string_view>
#include <type_traits>

using std::meta::str_lit;
using std::meta::token;
using std::meta::token_sequence;

// template <class... Ts> consteval auto str_lit(Ts const&...) -> token;
static_assert(std::is_same_v<decltype(str_lit("a")), token>);

static_assert(str_lit("hello") == ^^{ "hello" });
static_assert(token_kind_of(str_lit("hello")) == std::meta::token_kind::literal);
static_assert((^^{ \(str_lit("a", "b", "c")) }).size() == 1);

// The §2.2 use: str_lit(".", identifier_of(nsdm), "={}").
struct Config { int amount; };
static_assert(str_lit(".", identifier_of(^^Config::amount), "={}") == ^^{ ".amount={}" });

// The §2.7 / §2.8 use: one argument, a string_view.
static_assert(str_lit(identifier_of(^^Config::amount)) == ^^{ "amount" });
static_assert(str_lit(std::string_view("add")) == ^^{ "add" });

// Like id(), integers take part in the concatenation.
static_assert(str_lit("v", 1, ".", 2) == ^^{ "v1.2" });

// One literal: nothing is left for a later phase-6 concatenation, unlike two
// written literals joined after capture.
static_assert(token_sequence{str_lit("ab", "cd")} == ^^{ "abcd" });
static_assert(^^{ "ab" } + ^^{ "cd" } != str_lit("ab", "cd"));

// The empty string is a valid literal.
static_assert(str_lit("") == ^^{ "" });
static_assert(str_lit() == ^^{ "" });     // TODO(api): zero arguments, assumed to be ""

// Characters that need escaping in source form are escaped in the token.
// Not stated in the paper.  The token denotes exactly the given characters;
// it compares equal to the literal a user would write when that literal uses
// the simple escapes (strings compare by spelling).
static_assert(str_lit("say \"hi\"") == ^^{ "say \"hi\"" });
static_assert(str_lit("a\\b") == ^^{ "a\\b" });
static_assert(str_lit("line\n") == ^^{ "line\n" });

// str_lit token versus an interpolated string value — `\(sv)` for a
// string_view is dispatch case 4, "a token whose meaning is the value" (§2.2
// interpolates display_string_of(ty) that way), while str_lit makes a real
// string literal.  Here both are the same ordinary string literal token
// (see IMPLEMENTATION_NOTES.md).
static_assert(^^{ \(std::meta::str_lit(std::string_view("abc"))) } == ^^{ "abc" });
static_assert(^^{ \(str_lit("abc")) } == ^^{ "abc" });
