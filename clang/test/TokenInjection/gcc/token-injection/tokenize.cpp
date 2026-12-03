// Converted from gcc/testsuite/g++.dg/token-injection/tokenize.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// P4380R1 §2.3 — std::meta::tokenize(Ts const&...) lexes text built from its arguments into a token_sequence
// (the full §2.3 program, which injects the result, is m3/exit-literal-testing.C)

#include <cstdint>
#include <meta>
#include <string_view>
#include <type_traits>

using std::meta::tokenize;
using std::meta::token_sequence;

// template <class... Ts> consteval auto tokenize(Ts const&...) -> token_sequence;
static_assert(std::is_same_v<decltype(tokenize("a")), token_sequence>);

static_assert(tokenize("a + b") == ^^{ a + b });
static_assert(tokenize("f(x, y);") == ^^{ f(x, y); });
static_assert(tokenize("  spaced   out  ") == ^^{ spaced out });
static_assert(tokenize("a /* comment */ b // tail").size() == 2);
static_assert(tokenize("").empty());
static_assert(tokenize().empty());           // TODO(api): zero arguments assumed to be ""

// The arguments are concatenated first, then lexed (this is how §2.3 makes a
// suffixed literal: one token, not a number followed by an identifier).
constexpr std::uint64_t v = 6238072747940578789ull;
static_assert(tokenize(v, "ull") == ^^{ 6238072747940578789ull });
static_assert(tokenize(v, "ull").size() == 1);
static_assert(token_kind_of(tokenize(v, "ull")[0]) == std::meta::token_kind::literal);
static_assert(tokenize(1, "u") != ^^{ 1 u });
static_assert(tokenize("get_", "x") == ^^{ get_x });
static_assert(tokenize("a", "+", "b").size() == 3);
static_assert(tokenize("x", 1, " ", 2) == ^^{ x1 2 });
static_assert(tokenize(std::string_view("p->q")) == ^^{ p->q });

// Maximal munch applies to the text, as in a source file.
static_assert(tokenize(">>").size() == 1);
static_assert(tokenize("> >").size() == 2);
static_assert(tokenize("a+++b") == ^^{ a ++ + b });

// Round trip with display_string_of.
constexpr auto sample = ^^{ template <class T> auto f(T&& t) -> decltype(auto) { return t[0]; } };
static_assert(tokenize(display_string_of(sample)) == sample);

// The §2.3 shape, without the injection.
consteval bool literal_testing_shape() {
  constexpr auto fn = ^^{ popcount };
  auto t2 = std::meta::tokenize(v, "ull");
  auto q2 = ^^{ \(fn)(\(t2)) };
  return q2 == ^^{ popcount(6238072747940578789ull) } && q2.size() == 4;
}
static_assert(literal_testing_shape());

// tokenize and the preprocessor (user decision 2026-12-02): preprocessing
// happens before everything else; text made at compile time is lexed only.
// No preprocessor macro in it is expanded.
#define TWICE(x) x x
static_assert(tokenize("TWICE(a)").size() == 4);
static_assert(tokenize("TWICE(a)")[0] == std::meta::id("TWICE"));
static_assert(tokenize("TWICE")[0] == std::meta::id("TWICE"));

// tokenize of text a literal could not hold — a literal requires balanced
// braces (§2); tokenize has no stated restriction.  Unbalanced braces are
// accepted (the result simply cannot be written as one literal).  Text that
// does not lex is a hard error from the lexer (KNOWN_ISSUES.md), not tested.
static_assert(tokenize("{").size() == 1);
static_assert(tokenize("{") + tokenize("}") == ^^{ { } });
static_assert(tokenize("\"closed\"").size() == 1);
