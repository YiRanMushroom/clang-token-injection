// Converted from gcc/testsuite/g++.dg/token-injection/seq-subseq.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// P4380R1 §4.1 — token_sequence::subseq(pos, n = npos) returns a slice as a new token_sequence
// §2 spells it `subeq()` once (a typo); §4.1 and the examples say `subseq`.

#include <meta>
#include <type_traits>

using std::meta::token_sequence;

constexpr auto s = ^^{ a = > b + c };

static_assert(std::is_same_v<decltype(s.subseq(0)), token_sequence>);

static_assert(s.subseq(0) == s);
static_assert(s.subseq(0, s.size()) == s);
static_assert(s.subseq(0, token_sequence::npos) == s);
static_assert(s.subseq(0, 1) == ^^{ a });
static_assert(s.subseq(1, 2) == ^^{ = > });
static_assert(s.subseq(3) == ^^{ b + c });          // the §3.4 `tokens.subseq(i + 2)` form
static_assert(s.subseq(5) == ^^{ c });
static_assert(s.subseq(2, 0) == ^^{ });
static_assert(s.subseq(2, 0).empty());

// pos == size() is the empty tail.
static_assert(s.subseq(s.size()).empty());
static_assert((^^{ }).subseq(0).empty());

// A slice is an independent value (§2: "every copy is independent").
consteval bool slice_is_a_copy() {
  auto whole = ^^{ x y z };
  auto part = whole.subseq(1, 1);
  part += ^^{ w };
  return whole == ^^{ x y z } && part == ^^{ y w };
}
static_assert(slice_is_a_copy());

// Slices of one-token interpolations keep the token.
static_assert((^^{ int \(std::meta::id("v", 1)) ; }).subseq(1, 1) == ^^{ v1 });
static_assert((^^{ \(^^int) x }).subseq(0, 1) == ^^{ \(^^int) });

// Slicing does not re-lex: `>` `>` taken from two places stays two tokens.
static_assert(s.subseq(2, 1) + s.subseq(2, 1) != ^^{ >> });
static_assert((s.subseq(2, 1) + s.subseq(2, 1)).size() == 2);

// DECIDED (see IMPLEMENTATION_NOTES.md): subseq out of range — §4.1 gives the signature only.
// Implemented, following std::basic_string::substr: a count that runs past
// clang: the end is not clamped (R5); pos > size() makes the evaluation fail.
template <auto F>
constexpr bool is_constant = requires { typename std::integral_constant<int, (F(), 0)>; };
static_assert(!is_constant<[] { return s.subseq(4, 100).empty(); }>);   // clang: R5, the end is not clamped either
static_assert(is_constant<[] { return (^^{ a b }).subseq(2).empty(); }>);
static_assert(!is_constant<[] { return (^^{ a b }).subseq(3).empty(); }>);
