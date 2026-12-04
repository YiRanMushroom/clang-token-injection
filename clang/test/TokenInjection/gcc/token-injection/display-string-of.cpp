// Converted from gcc/testsuite/g++.dg/token-injection/display-string-of.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// Project form of P4380R1 §2.3 stringize (user decision 2026-12-02: stringize is removed) — std::meta::display_string_of(token_sequence) and display_string_of(token): a description for debugging, as a string_view

#include <meta>
#include <string_view>
#include <type_traits>

using std::meta::token_sequence;
using namespace std::literals;

// consteval auto display_string_of(token_sequence) -> string_view;
// consteval auto display_string_of(token) -> string_view;
static_assert(std::is_same_v<decltype(display_string_of(^^{ a })), std::string_view>);
static_assert(std::is_same_v<decltype(display_string_of((^^{ a })[0])), std::string_view>);

// A single token is its spelling.
static_assert(display_string_of((^^{ popcount })[0]) == "popcount"sv);
static_assert(display_string_of((^^{ << })[0]) == "<<"sv);
static_assert(display_string_of((^^{ 42ull })[0]) == "42ull"sv);
static_assert(display_string_of((^^{ "text" })[0]) == "\"text\""sv);
static_assert(display_string_of(std::meta::id("p", 0)) == "p0"sv);
static_assert(display_string_of(std::meta::str_lit("a", 1)) == "\"a1\""sv);
static_assert(display_string_of(^^{ return }) == "return"sv);          // one-token sequence

// The §3.2 use: `char const* op = display_string_of(^^{ \(operator_of(cond)) });`
static_assert(display_string_of(^^{ \(std::meta::operators::op_equals_equals) }) == "=="sv);
static_assert(display_string_of(^^{ \(std::meta::operators::op_less_equals) }) == "<="sv);

// The empty sequence gives the empty string.
static_assert(display_string_of(^^{ }) == ""sv);

// The result is usable as a null-terminated string after the call returns.
constexpr char const* kept = display_string_of(^^{ kept }).data();
static_assert(kept[0] == 'k' && kept[4] == '\0');

// DECIDED (see IMPLEMENTATION_NOTES.md): display_string_of spacing — the format is shown by example only
// and the examples disagree with any simple rule: §2.3 prints
// `popcount(6238072747940578789ull)` (no spaces), §2.11 prints
// `+[]( void const* obj , std::ostream & p0)-> void { return ... }`.
// Implemented only what any format must satisfy: lexing the text again
// gives the same tokens, and the §2.3 call shape has no spaces.
constexpr auto sample = ^^{ auto f(int x) -> int { return x >> 1 > > 2; } };
static_assert(std::meta::tokenize(display_string_of(sample)) == sample);
static_assert(std::meta::tokenize(display_string_of(^^{ a + +b - -c })) == ^^{ a + +b - -c });
static_assert(std::meta::tokenize(display_string_of(^^{ x < ::y })) == ^^{ x < ::y });
static_assert(display_string_of(^^{ popcount(1ull) }) == "popcount(1ull)"sv);   // TODO(api): from the §2.3 output

// DECIDED (see IMPLEMENTATION_NOTES.md): display_string_of of artificial tokens — an entity token from
// `\(info)` or a value token from `\(value)` has no spelling.  The AST dump
// in §2.2 is not display_string_of output.  Implemented: something printable and
// non-empty comes back (display_string_of for an entity, the value's digits
// for an integer); the exact text is not tested, and round-tripping through
// tokenize is not expected to reproduce the token.
static_assert(display_string_of(^^{ \(^^int) })[0] != '\0');
static_assert(display_string_of(^^{ \(std::meta::reflect_constant(42)) }) == "std::meta::reflect_constant(42)"sv);
