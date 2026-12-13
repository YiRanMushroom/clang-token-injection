// Converted from gcc/testsuite/g++.dg/token-injection/macro-split-commas.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fproc-macro -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// P4380R1 §3.12, project form (raw-token macro) — gtl::split_commas(ts): the pieces of a sequence between its top-level commas
// PROJECT DESIGN (milestones-r1.md M5).  The compiler hands a macro one
// unsplit sequence; this library function is the usual way to get arguments
// out of it.  The paper writes the same function by hand with the token API
// (§3.12, m4/exit-using.C).  Commas inside ( ), [ ] and { } do not split;
// `<` `>` are not brackets.
// TODO(api): assumed signature
//   consteval auto gtl::split_commas(token_sequence) -> std::vector<token_sequence>;

#include <cstddef>
#include <meta>
#include <gtl/tokens>
#include <string_view>
#include <vector>

using seq = std::meta::token_sequence;
using gtl::split_commas;

// On plain literals: an ordinary library function, no macro involved.
static_assert(gtl::split_commas(^^{ a, b, c }).size() == 3);
static_assert(gtl::split_commas(^^{ a, b, c })[1] == ^^{ b });
static_assert(gtl::split_commas(^^{ a b c }).size() == 1);
static_assert(gtl::split_commas(^^{ f(a, b), g[c, d], h{e, f} }).size() == 3);
static_assert(gtl::split_commas(^^{ f(a, b), g[c, d], h{e, f} })[0] == ^^{ f(a, b) });
static_assert(gtl::split_commas(^^{ (a, (b, c)), d })[0] == ^^{ (a, (b, c)) });

// `<` `>` do not nest: tokens cannot tell a template argument list from
// comparisons.
static_assert(gtl::split_commas(^^{ std::pair<int, long> }).size() == 2);
static_assert(gtl::split_commas(^^{ (std::pair<int, long>) }).size() == 1);
static_assert(gtl::split_commas(^^{ a < b, c > d }).size() == 2);

// DECIDED (M5): an empty sequence has no pieces (the paper's hand-written
// version returns one empty piece); other empty pieces are kept (`a,,b` is
// three, `a,` is two).
static_assert(gtl::split_commas(^^{ }).size() == 0);
static_assert(gtl::split_commas(^^{ }).empty());
static_assert(gtl::split_commas(^^{ a, }).size() == 2);
static_assert(gtl::split_commas(^^{ a, }).back().empty());
static_assert(gtl::split_commas(^^{ a,,b }).size() == 3);
static_assert(gtl::split_commas(^^{ , }).size() == 2);

// DECIDED (M5): unbalanced brackets in the input of split_commas.
// A literal only needs balanced braces (§2), so `^^{ a, ( b, c }` is a valid
// sequence.  Assumed: no error; a comma is "top level" when the running
// depth is zero, and a stray closing bracket does not go below zero.
static_assert(gtl::split_commas(^^{ a, ( b, c }).size() == 2);
static_assert(gtl::split_commas(^^{ a ), b }).size() == 2);

// In a macro: the usual use.
consteval auto nargs(seq, seq args) -> seq {
  return ^^{ \(std::meta::reflect_constant(gtl::split_commas(args).size())) };
} consteval nargs!(...) = nargs;
static_assert(nargs!() == 0);
static_assert(nargs!(x) == 1);
static_assert(nargs!(x, y, z) == 3);
static_assert(nargs!(f(x, y), {1, 2}) == 2);

consteval auto second(seq, seq args) -> seq {
  auto parts = gtl::split_commas(args);
  if (parts.size() != 2) throw "second! takes exactly two arguments";
  return parts[1];
} consteval second!(...) = second;
static_assert(second!(1, 2 + 3) == 5);
constexpr int too_many = second!(1, 2, 3);      // expected-error {{}}  the macro's own arity check
constexpr int too_few = second!(1);             // expected-error {{}}

// A piece is a subsequence of the argument: it keeps the source text and
// location of its tokens (query-source-text.C).
consteval auto second_text(seq, seq args) -> seq {
  return ^^{ \(std::meta::str_lit(source_text_of(gtl::split_commas(args)[1]))) };
} consteval second_text!(...) = second_text;
static_assert(std::string_view(second_text!(a, b + c)) == "b + c");

// Alternative tokens and digraphs for brackets count as the brackets they are.
static_assert(gtl::split_commas(^^{ a<:1, 2:>, b }).size() == 2);
