// recon/spec/behavior.md 17.1, example 6: a hand-written parser with gtl::token_cursor.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify %s

#include <gtl/tokens>
#include <type_traits>
#include <utility>
using namespace std::meta;
using seq = token_sequence;

consteval token_sequence pair_impl(token_sequence args) {   // pair!(k => v)
  gtl::token_cursor c(args);
  auto k = c.until_top_level("=>");
  if (!c.expect("=>", "pair!: expected '=>'")) return ^^{ 0 };
  auto v = c.until_top_level(",");
  return ^^{ std::pair(\(k), \(v)) };
}

static_assert(pair_impl(^^{ k => v }) == ^^{ std::pair(k, v) });
static_assert(pair_impl(^^{ f(a => b) => g[1, 2], rest }) == ^^{ std::pair(f(a => b), g[1, 2]) });

// pair!(k => v)
consteval seq pair_macro(seq, seq args) { return pair_impl(args); }
consteval pair!(...) = pair_macro;

constexpr auto p = pair!(1 => 2.5);
static_assert(std::is_same_v<decltype(p), const std::pair<int, double>> && p.first == 1 && p.second == 2.5);

// Without `=>`: the error is reported at the current token (here the end: the last token), and the placeholder
// tokens are still returned.
constexpr auto q = pair!(1, 2);                    // expected-error {{pair!: expected '=>'}}
static_assert(std::is_same_v<decltype(q), const int> && q == 0);
