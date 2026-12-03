// Converted from gcc/testsuite/g++.dg/token-injection/concat-plus-no-paste.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// P4380R1 §2 — concatenation with + / += never pastes tokens: sequences operate after preprocessing, there is no `##`
// (replaces the P3294R2-era not-planned/plus-operator.C; the interpolation
// form of the same rule is m1/concat-no-paste.C)

#include <meta>

using std::meta::token_sequence;

// identifiers
static_assert(^^{ a } + ^^{ b } == ^^{ a b });
static_assert(^^{ a } + ^^{ b } != ^^{ ab });
static_assert((^^{ a } + ^^{ b }).size() == 2);

// punctuators that could form a longer one
static_assert(^^{ + } + ^^{ + } != ^^{ ++ });
static_assert(^^{ > } + ^^{ > } != ^^{ >> });
static_assert(^^{ < } + ^^{ : } != ^^{ <: });
static_assert(^^{ - } + ^^{ > } != ^^{ -> });
static_assert(^^{ : } + ^^{ : } != ^^{ :: });
static_assert((^^{ + } + ^^{ + }).size() == 2);
static_assert(^^{ + } + ^^{ + } == ^^{ + + });

// numbers and suffixes
static_assert(^^{ 1 } + ^^{ 2 } != ^^{ 12 });
static_assert(^^{ 1 } + ^^{ ull } != ^^{ 1ull });
static_assert(^^{ 1 } + ^^{ ull } == ^^{ 1 ull });

// string literals: phase 6 is over, they stay two tokens
static_assert(^^{ "abc" } + ^^{ "def" } != ^^{ "abcdef" });
static_assert((^^{ "abc" } + ^^{ "def" }).size() == 2);

// the same through +=, through a single token, and through tokens made by id()
constexpr auto tok2 = [] {
  auto t = ^^{ a };
  t += ^^{ b };
  return t;
}();
static_assert(tok2 == ^^{ a b });
static_assert(tok2 != ^^{ ab });

static_assert(^^{ a } + (^^{ b })[0] != ^^{ ab });
static_assert((^^{ a })[0] + ^^{ b } != ^^{ ab });
static_assert(^^{ get_ } + std::meta::id("x") != ^^{ get_x });
static_assert(^^{ get_ } + std::meta::id("x") == ^^{ get_ x });

// Pasting is done on purpose, with id() / str_lit() / tokenize().
static_assert(token_sequence{std::meta::id("get_", "x")} == ^^{ get_x });
static_assert(std::meta::tokenize(1, "ull") == ^^{ 1ull });
