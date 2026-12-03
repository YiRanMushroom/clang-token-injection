// Converted from gcc/testsuite/g++.dg/token-injection/seq-iteration.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// P4380R1 §4.1 — iterating a token_sequence: range-for, begin()/end(), iterator arithmetic, std::ranges algorithms
// The uses are the ones in §3.4 (range-for, index loop) and §3.12 (find_if,
// `lb[-1]`, `item.end() - 1`, subrange).

#include <algorithm>
#include <meta>
#include <optional>
#include <ranges>
#include <type_traits>

using std::meta::token;
using std::meta::token_sequence;

constexpr auto s = ^^{ lib :: { a , b } };

// §4.1 has `token const*`; here begin()/end() return a random access
// iterator class whose operator* returns a token by value.
static_assert(std::is_same_v<decltype(s.begin()), token_sequence::iterator>);
static_assert(std::is_same_v<decltype(s.end()), token_sequence::iterator>);
static_assert(std::random_access_iterator<token_sequence::iterator>);
static_assert(std::is_same_v<decltype(*s.begin()), token>);
static_assert(s.end() - s.begin() == 7);
static_assert(std::ranges::distance(s) == 7);
static_assert(std::ranges::size(s) == 7);

// Range-for by value, as §3.4 writes it.
consteval int count_identifiers(token_sequence ts) {
  int n = 0;
  for (std::meta::token tok : ts) {
    if (token_kind_of(tok) == std::meta::token_kind::identifier) ++n;
  }
  return n;
}
static_assert(count_identifiers(s) == 3);
static_assert(count_identifiers(^^{ }) == 0);

// Index loop, as the `fun` macro of §3.4 writes it.
consteval std::optional<std::size_t> find_arrow(token_sequence tokens) {
  for (std::size_t i = 0; i + 1 < tokens.size(); ++i) {
    auto const tok = tokens[i];
    if (tok == ^^{ = } && tokens[i + 1] == ^^{ > }) return i;
  }
  return std::nullopt;
}
static_assert(find_arrow(^^{ p = > p.x }) == 1);
static_assert(find_arrow(^^{ p == p.x }) == std::nullopt);

// Algorithms and iterator arithmetic, as §3.12 writes them.
consteval bool is_left_brace(token t) {
  return token_kind_of(t) == std::meta::token_kind::punctuator
      && punctuator_of(t) == std::meta::punctuator::left_brace;
}
consteval bool section_3_12_shape() {
  token_sequence item = ^^{ lib :: { a , b } };
  auto lb = std::ranges::find_if(item, is_left_brace);
  if (lb == item.end() || lb == item.begin()) return false;
  if (lb[-1] != ^^{ :: }) return false;
  token_sequence head = token_sequence(std::ranges::subrange(item.begin(), lb));
  token_sequence inner = token_sequence(std::ranges::subrange(lb + 1, item.end() - 1));
  return head == ^^{ lib :: } && inner == ^^{ a , b } && lb - item.begin() == 2;
}
static_assert(section_3_12_shape());

consteval bool not_found() {
  token_sequence item = ^^{ a b c };
  return std::ranges::find_if(item, is_left_brace) == item.end();
}
static_assert(not_found());

// Other standard algorithms see an ordinary random access range.
consteval bool algorithms() {
  auto ts = ^^{ a , b , c };
  auto commas = std::ranges::count_if(ts, [](token t) {
    return token_kind_of(t) == std::meta::token_kind::punctuator;
  });
  auto rev = token_sequence(std::views::reverse(ts));
  auto firsts = token_sequence(ts | std::views::take(1));
  return commas == 2 && rev == ^^{ c , b , a } && firsts == ^^{ a };
}
static_assert(algorithms());

// Out of range: throws std::meta::exception.
template <auto F>
constexpr bool is_constant = requires { typename std::integral_constant<int, (F(), 0)>; };
static_assert(is_constant<[] { return *(^^{ a }).begin() == ^^{ a }; }>);
static_assert(!is_constant<[] { return *(^^{ a }).end() == ^^{ a }; }>);
