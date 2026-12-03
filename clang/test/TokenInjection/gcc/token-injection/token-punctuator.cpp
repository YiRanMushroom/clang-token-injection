// Converted from gcc/testsuite/g++.dg/token-injection/token-punctuator.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// P4380R1 §4.1 — punctuator_of(token), enum class punctuator and symbol_of(punctuator)
// §4.1 elides the enumerator list (`enum class punctuator { /* ... */ };`).
// Only the eight enumerators that §3.12 uses are relied on here.

#include <meta>
#include <string_view>
#include <type_traits>

using std::meta::punctuator;
using std::meta::token;
using std::meta::token_kind;
using std::meta::token_sequence;

static_assert(std::is_scoped_enum_v<punctuator>);
static_assert(std::is_same_v<decltype(punctuator_of((^^{ , })[0])), punctuator>);
static_assert(std::is_same_v<decltype(symbol_of(punctuator::comma)), std::string_view>);

consteval punctuator punct(token_sequence one) { return punctuator_of(one[0]); }

static_assert(punct(^^{ ( }) == punctuator::left_paren);
static_assert(punct(^^{ ) }) == punctuator::right_paren);
static_assert(punct(^^{ [ }) == punctuator::left_square);
static_assert(punct(^^{ ] }) == punctuator::right_square);
static_assert(punct(^^{ , }) == punctuator::comma);
static_assert(punct(^^{ :: }) == punctuator::colon_colon);
// Braces must be balanced inside a literal, so take them from a pair.
constexpr auto braces = ^^{ { } };
static_assert(punctuator_of(braces[0]) == punctuator::left_brace);
static_assert(punctuator_of(braces[1]) == punctuator::right_brace);

// symbol_of gives the spelling.
static_assert(symbol_of(punctuator::left_paren) == "(");
static_assert(symbol_of(punctuator::right_paren) == ")");
static_assert(symbol_of(punctuator::left_square) == "[");
static_assert(symbol_of(punctuator::right_square) == "]");
static_assert(symbol_of(punctuator::left_brace) == "{");
static_assert(symbol_of(punctuator::right_brace) == "}");
static_assert(symbol_of(punctuator::comma) == ",");
static_assert(symbol_of(punctuator::colon_colon) == "::");
static_assert(symbol_of(punct(^^{ :: })) == display_string_of((^^{ :: })[0]));

// The `is` helper of §3.12, verbatim.
consteval auto is(token t, punctuator p) -> bool {
  return token_kind_of(t) == token_kind::punctuator
      and punctuator_of(t) == p;
}
static_assert(is((^^{ , })[0], punctuator::comma));
static_assert(!is((^^{ , })[0], punctuator::colon_colon));
static_assert(!is((^^{ comma })[0], punctuator::comma));       // an identifier: short-circuits
static_assert(!is((^^{ "," })[0], punctuator::comma));         // a literal

// Bracket depth, the core of §3.12's split_commas.
consteval int max_depth(token_sequence r) {
  int depth = 0, best = 0;
  for (token t : r) {
    if (token_kind_of(t) != token_kind::punctuator) continue;
    switch (punctuator_of(t)) {
    case punctuator::left_paren:
    case punctuator::left_square:
    case punctuator::left_brace:
      if (++depth > best) best = depth;
      break;
    case punctuator::right_paren:
    case punctuator::right_square:
    case punctuator::right_brace:
      --depth;
      break;
    default:
      break;
    }
  }
  return depth == 0 ? best : -1;
}
static_assert(max_depth(^^{ a, b }) == 0);
static_assert(max_depth(^^{ f(a[0], {1, 2}) }) == 2);
static_assert(max_depth(^^{ ( ( }) == -1);          // unbalanced ( ) are legal in a literal

// A punctuator value interpolates to its token (dispatch case 3).
static_assert(^^{ a \(punctuator::comma) b } == ^^{ a, b });
static_assert(punct(^^{ \(punctuator::colon_colon) }) == punctuator::colon_colon);

// DECIDED (see IMPLEMENTATION_NOTES.md): the punctuator enumeration — which tokens are punctuators
// for punctuator_of, and their enumerator names, are not given.  Assumed
// here: every token of kind `punctuator` is accepted, operators included
// (token_kind has no separate operator kind), with names in the style of the
// eight known ones.  Only acceptance is tested, not names.
template <auto F>
constexpr bool is_constant = requires { typename std::integral_constant<int, (F(), 0)>; };
static_assert(is_constant<[] { return symbol_of(punctuator_of((^^{ ; })[0])) == ";"; }>);
static_assert(is_constant<[] { return symbol_of(punctuator_of((^^{ + })[0])) == "+"; }>);
static_assert(is_constant<[] { return symbol_of(punctuator_of((^^{ ... })[0])) == "..."; }>);
static_assert(symbol_of(punct(^^{ -> })) == "->");

// DECIDED (see IMPLEMENTATION_NOTES.md): digraphs — `<%` `%>` `<:` `:>` are alternative spellings
// of `{` `}` `[` `]`.  Whether they count as braces for the balance rule of a
// literal, and what punctuator_of / symbol_of report for them, is not stated.
// Implemented: same punctuator as the primary spelling; symbol_of gives the
// primary spelling.  The balance rule is tested in m1.
static_assert(punct(^^{ <: }) == punctuator::left_square);
static_assert(punct(^^{ :> }) == punctuator::right_square);
