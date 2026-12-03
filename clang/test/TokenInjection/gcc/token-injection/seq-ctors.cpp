// Converted from gcc/testsuite/g++.dg/token-injection/seq-ctors.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// P4380R1 §4.1 — token_sequence constructors: default, initializer_list<token>, explicit from a range of token

#include <initializer_list>
#include <meta>
#include <ranges>
#include <type_traits>
#include <vector>

using std::meta::token;
using std::meta::token_sequence;

// Default: the empty sequence, same as `^^{ }`.
constexpr token_sequence e1;
static_assert(e1.empty());
static_assert(e1 == ^^{ });
static_assert(token_sequence() == ^^{ });
static_assert(token_sequence().size() == 0);

// §3.12 relies on value-initialized elements: std::vector<token_sequence>(1).
consteval bool vector_of_empty() {
  auto out = std::vector<token_sequence>(1);
  return out.size() == 1 && out.back().empty();
}
static_assert(vector_of_empty());

// initializer_list<token>.
consteval bool from_init_list() {
  auto p = ^^{ a + b };
  token_sequence s{p[0], p[1], p[2]};
  token_sequence one{p[1]};
  token_sequence il = {std::meta::id("x"), p[1], std::meta::id("y", 2)};
  return s == p && one == ^^{ + } && one.size() == 1 && il == ^^{ x + y2 };
}
static_assert(from_init_list());

// explicit token_sequence(R&&) for a range of token.
consteval bool from_range() {
  auto p = ^^{ f ( a , b ) };
  // the form §3.12 uses
  auto mid = token_sequence(std::ranges::subrange(p.begin() + 2, p.end() - 1));
  // a container of tokens
  std::vector<token> v(p.begin(), p.end());
  auto all = token_sequence(v);
  // a range that is not contiguous
  auto rev = token_sequence(std::views::reverse(v));
  // an empty range
  auto none = token_sequence(std::ranges::subrange(p.begin(), p.begin()));
  return mid == ^^{ a , b } && all == p && rev == ^^{ ) b , a ( f } && none.empty();
}
static_assert(from_range());

// The range constructor is explicit; the other two are not.
static_assert(std::is_constructible_v<token_sequence, std::vector<token>&>);
static_assert(!std::is_convertible_v<std::vector<token>&, token_sequence>);
static_assert(std::is_convertible_v<std::initializer_list<token>, token_sequence>);
// A single token does not convert on its own (it needs braces or `+`).
static_assert(!std::is_convertible_v<token, token_sequence>);
// A range of something else is not accepted.
static_assert(!std::is_constructible_v<token_sequence, std::vector<int>&>);
static_assert(!std::is_constructible_v<token_sequence, std::vector<std::meta::info>&>);
