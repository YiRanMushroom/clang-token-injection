// Converted from gcc/testsuite/g++.dg/token-injection/interp-token-operators-punctuator.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// P4380R1 §2 — interpolation dispatch case 3: a std::meta::token, std::meta::operators or std::meta::punctuator interpolates to that token
// "e.g. \(std::meta::operators::op_equals_equals) yields the token ==".
// (dispatch on sequence / info / other values is M1: m1/interp-dispatch.C)

#include <meta>
#include <string_view>

using std::meta::token;
using std::meta::token_sequence;

// operators
static_assert(^^{ \(std::meta::operators::op_equals_equals) } == ^^{ == });
static_assert(^^{ a \(std::meta::operators::op_plus) b } == ^^{ a + b });
static_assert(^^{ operator \(std::meta::operators::op_pipe_equals) } == ^^{ operator |= });
static_assert((^^{ \(std::meta::operators::op_less_less) }).size() == 1);
static_assert(token_kind_of((^^{ \(std::meta::operators::op_star) })[0])
              == std::meta::token_kind::punctuator);

// The result is the real token, not a value token holding an enumerator.
static_assert(^^{ \(std::meta::operators::op_plus) } != ^^{ \(std::meta::reflect_constant(static_cast<int>(std::meta::operators::op_plus))) });

// punctuator
static_assert(^^{ f \(std::meta::punctuator::left_paren) x \(std::meta::punctuator::right_paren) } == ^^{ f(x) });
static_assert(^^{ a \(std::meta::punctuator::comma) b } == ^^{ a, b });
static_assert(^^{ \(std::meta::punctuator::colon_colon) x } == ^^{ ::x });
// Interpolated brace tokens are not counted by the balance rule of the
// literal they are written in: the rule applies to the written tokens.
static_assert(^^{ \(std::meta::punctuator::left_brace) \(std::meta::punctuator::right_brace) } == ^^{ { } });

// token: one taken from another sequence, or made by id() / str_lit()
constexpr auto src = ^^{ x << y };
static_assert(^^{ l \(src[1]) r } == ^^{ l << r });               // §3.6 `\(pattern[1])`
static_assert(^^{ \(src[2]) \(src[1]) \(src[0]) } == ^^{ y << x });
static_assert(^^{ \(std::meta::id("p", 0)) } == ^^{ p0 });
static_assert(^^{ puts(\(std::meta::str_lit("a", 1))) } == ^^{ puts("a1") });
static_assert(^^{ \(src.front()) } == src.subseq(0, 1));

// A token interpolates as itself whatever its kind, artificial ones included.
constexpr auto mixed = ^^{ int 42 "s" \(^^long) \(std::meta::reflect_constant(7)) };
consteval bool each_token_round_trips() {
  for (token t : mixed) {
    if (^^{ \(t) } != token_sequence{t}) return false;
  }
  return true;
}
static_assert(each_token_round_trips());

// The §2.10 shape (written with `\( )`; the paper uses `$op`): an operator
// passed as a value becomes the operator token in a declaration.
consteval token_sequence binary(std::meta::operators op, std::meta::operators op_eq) {
  return ^^{
    constexpr auto operator \(op)(E lhs, E rhs) -> E { return E(+lhs \(op) +rhs); }
    constexpr auto operator \(op_eq)(E& lhs, E rhs) -> E& { lhs = lhs \(op) rhs; return lhs; }
  };
}
static_assert(binary(std::meta::operators::op_pipe, std::meta::operators::op_pipe_equals) == ^^{
    constexpr auto operator |(E lhs, E rhs) -> E { return E(+lhs | +rhs); }
    constexpr auto operator |=(E& lhs, E rhs) -> E& { lhs = lhs | rhs; return lhs; }
});

// The §3.2 shape: the operator of a comparison, as a token and as text.
consteval bool operator_text() {
  auto op = std::meta::operators::op_less_equals;
  return std::string_view(display_string_of(^^{ \(op) })) == "<=";
}
static_assert(operator_text());

// DECIDED (see IMPLEMENTATION_NOTES.md): interpolating operators with no single token —
// op_parentheses, op_square_brackets, op_array_new, op_array_delete.
// Implemented: op_parentheses and op_square_brackets give the two tokens
// `(` `)` and `[` `]` (so `operator \(op)` declares the operator), although
// §2 says "that token"; the array forms give `new [ ]` / `delete [ ]`.
static_assert(^^{ operator \(std::meta::operators::op_parentheses) } == ^^{ operator () });
static_assert(^^{ operator \(std::meta::operators::op_square_brackets) } == ^^{ operator [] });
