// Converted from gcc/testsuite/g++.dg/token-injection/concat-plus.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// P4380R1 §4.1 — concatenation with + and +=: all five forms (sequence/sequence, sequence/token, token/sequence)
// §2: "Two token_sequences can be concatenated via + or +=."

#include <meta>
#include <ranges>
#include <type_traits>

using std::meta::token;
using std::meta::token_sequence;

constexpr auto ab = ^^{ a b };
constexpr auto cd = ^^{ c d };

// operator+(token_sequence const&) const
static_assert(ab + cd == ^^{ a b c d });
static_assert(std::is_same_v<decltype(ab + cd), token_sequence>);
static_assert(^^{ f( } + ^^{ x ) } == ^^{ f(x) });      // unbalanced pieces are fine

// operator+(token) const
static_assert(ab + cd[0] == ^^{ a b c });
static_assert(ab + std::meta::id("x", 1) == ^^{ a b x1 });
static_assert(std::is_same_v<decltype(ab + cd[0]), token_sequence>);

// friend operator+(token, token_sequence)
static_assert(cd[1] + ab == ^^{ d a b });
static_assert(std::meta::id("f") + ^^{ () } == ^^{ f() });
static_assert(std::is_same_v<decltype(cd[1] + ab), token_sequence>);

// operator+=(token_sequence const&)
consteval token_sequence append_seq() {
  auto t = ^^{ a };
  t += ^^{ b };
  t += ^^{ };
  t += ^^{ c d };
  return t;
}
static_assert(append_seq() == ^^{ a b c d });

// operator+=(token)
consteval token_sequence append_tok() {
  auto t = ^^{ int };
  t += std::meta::id("v", 7);
  t += (^^{ ; })[0];
  return t;
}
static_assert(append_tok() == ^^{ int v7; });

// Both += forms return token_sequence&, so they chain.
consteval bool returns_reference() {
  auto t = ^^{ a };
  token_sequence& r1 = (t += ^^{ b });
  token_sequence& r2 = (t += std::meta::id("c"));
  (t += ^^{ d }) += ^^{ e };
  return &r1 == &t && &r2 == &t && t == ^^{ a b c d e };
}
static_assert(returns_reference());

// The empty sequence is the identity; + is associative; + does not modify.
static_assert(ab + ^^{ } == ab);
static_assert(^^{ } + ab == ab);
static_assert(token_sequence() + token_sequence() == ^^{ });
static_assert((ab + cd) + ab == ab + (cd + ab));
static_assert((ab + cd, ab) == ^^{ a b });
static_assert((ab + cd).size() == ab.size() + cd.size());

// The §3.12 shape: prefix + a sequence built from a range.
consteval bool prefix_plus_range() {
  token_sequence prefix = ^^{ :: lib :: };
  token_sequence item = ^^{ inner :: { c , d } };
  token_sequence head = prefix + token_sequence(std::ranges::subrange(item.begin(), item.begin() + 2));
  return head == ^^{ ::lib::inner:: };
}
static_assert(prefix_plus_range());

// The §3.9 shape: start from token_sequence() and += in a loop.
consteval token_sequence repeat(token_sequence piece, int n) {
  auto out = std::meta::token_sequence();
  for (int i = 0; i < n; ++i) out += piece;
  return out;
}
static_assert(repeat(^^{ x; }, 3) == ^^{ x; x; x; });
static_assert(repeat(^^{ x; }, 0).empty());

// + agrees with interpolating both operands (the M1 way to concatenate).
static_assert(ab + cd == ^^{ \(ab) \(cd) });

// §4.1 has no token + token.  Two tokens are joined through a sequence.
static_assert(token_sequence{ab[0]} + cd[0] == ^^{ a c });
