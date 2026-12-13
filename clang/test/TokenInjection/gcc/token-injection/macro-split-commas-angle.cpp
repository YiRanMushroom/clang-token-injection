// Converted from gcc/testsuite/g++.dg/token-injection/macro-split-commas-angle.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fproc-macro -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// M5: gtl::split_commas(ts, {.angle_brackets = true}) also balances < >.
// DECIDED (user, 2026-12-01): every `<` opens, every `>` closes, `>>`
// closes two; a `>` with nothing open is an ordinary token; an unclosed `<`
// keeps the rest in one piece.  The default does not balance < >.

#include <meta>
#include <gtl/tokens>
#include <string_view>
using namespace std::literals;
using gtl::split_commas;
using std::meta::display_string_of;

constexpr gtl::split_options angle { .angle_brackets = true };

// std::map<int, T>, x
static_assert(gtl::split_commas(^^{ std::map<int, T>, x }).size() == 3);
static_assert(gtl::split_commas(^^{ std::map<int, T>, x }, angle).size() == 2);
static_assert(display_string_of(gtl::split_commas(^^{ std::map<int, T>, x }, angle)[0])
	      == display_string_of(^^{ std::map<int, T> }));
static_assert(display_string_of(gtl::split_commas(^^{ std::map<int, T>, x }, angle)[1]) == "x"sv);
static_assert(gtl::split_commas(^^{ std::map<int, T>, x }, { .angle_brackets = true }).size() == 2);

// vector<vector<int>>, y : `>>` closes two
static_assert(gtl::split_commas(^^{ vector<vector<int>>, y }, angle).size() == 2);
static_assert(display_string_of(gtl::split_commas(^^{ vector<vector<int>>, y }, angle)[1]) == "y"sv);
static_assert(gtl::split_commas(^^{ a<b<c, d>>, e, f<g, h> }, angle).size() == 3);
static_assert(gtl::split_commas(^^{ a<b<c, d>>, e, f<g, h> }).size() == 5);

// The caveat: a comparison opens a bracket that is never closed.
static_assert(gtl::split_commas(^^{ a < b, c }, angle).size() == 1);
static_assert(gtl::split_commas(^^{ a < b, c }).size() == 2);
static_assert(gtl::split_commas(^^{ x, a < b, c, d }, angle).size() == 2);

// A `>` with nothing open is an ordinary token.
static_assert(gtl::split_commas(^^{ a > b, c }, angle).size() == 2);
static_assert(gtl::split_commas(^^{ a >> b, c }, angle).size() == 2);
static_assert(gtl::split_commas(^^{ p->q, r }, angle).size() == 2);

// Parentheses still protect, and a closing bracket ends the `<` opened
// inside it.
static_assert(gtl::split_commas(^^{ (a < b), c }, angle).size() == 2);
static_assert(gtl::split_commas(^^{ f(a < b, c), d }, angle).size() == 2);
static_assert(gtl::split_commas(^^{ m<(1, 2), int>, z }, angle).size() == 2);

// In a macro.
consteval auto count_types(std::meta::token_sequence, std::meta::token_sequence args)
  -> std::meta::token_sequence
{
  return ^^{ \(std::meta::reflect_constant(gtl::split_commas(args, { .angle_brackets = true }).size())) };
} consteval count_types!(...) = count_types;
template<class, class> struct map;
template<class> struct vec;
static_assert(count_types!(map<int, vec<long>>, vec<vec<int>>, int) == 3);
