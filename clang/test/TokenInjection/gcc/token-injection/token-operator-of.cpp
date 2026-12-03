// Converted from gcc/testsuite/g++.dg/token-injection/token-operator-of.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// P4380R1 §4.1 — operator_of(token) returns the std::meta::operators enumerator of an operator token

#include <meta>
#include <type_traits>

using std::meta::token_sequence;
using enum std::meta::operators;

// consteval auto operator_of(token tok) -> operators;  // must be an operator
static_assert(std::is_same_v<decltype(operator_of((^^{ + })[0])), std::meta::operators>);

consteval std::meta::operators op(token_sequence one) { return operator_of(one[0]); }

static_assert(op(^^{ + }) == op_plus);
static_assert(op(^^{ - }) == op_minus);
static_assert(op(^^{ * }) == op_star);
static_assert(op(^^{ == }) == op_equals_equals);
static_assert(op(^^{ != }) == op_exclamation_equals);
static_assert(op(^^{ < }) == op_less);
static_assert(op(^^{ <= }) == op_less_equals);
static_assert(op(^^{ <=> }) == op_spaceship);
static_assert(op(^^{ << }) == op_less_less);
static_assert(op(^^{ += }) == op_plus_equals);
static_assert(op(^^{ ++ }) == op_plus_plus);
static_assert(op(^^{ | }) == op_pipe);
static_assert(op(^^{ |= }) == op_pipe_equals);
static_assert(op(^^{ && }) == op_ampersand_ampersand);
static_assert(op(^^{ -> }) == op_arrow);
static_assert(op(^^{ , }) == op_comma);

// A token carries no arity: unary and binary uses are the same token.
static_assert(operator_of((^^{ -x })[0]) == operator_of((^^{ a - b })[1]));

// Round trip: an `operators` value interpolates to its token (dispatch case
// 3, m2/interp-token-operators-punctuator.C).
static_assert(^^{ \(op(^^{ << })) } == ^^{ << });
static_assert(op(^^{ \(op_caret_equals) }) == op_caret_equals);

// The §3.6 shape: pull the operator out of a three-token pattern and reuse it.
consteval token_sequence apply_pattern(token_sequence pattern) {
  if (pattern.size() != 3) return ^^{ };
  return ^^{ l \(operator_of(pattern[1])) r };
}
static_assert(apply_pattern(^^{ x << y }) == ^^{ l << r });
static_assert(apply_pattern(^^{ x <=> y }) == ^^{ l <=> r });

// It is an overload next to the P2996 operator_of(info) (operator functions)
// and the §4.1 operator_of(info) on a macro argument (M5).
struct S { bool operator==(S const&) const; };
static_assert(operator_of(^^S::operator==) == op(^^{ == }));

// DECIDED (see IMPLEMENTATION_NOTES.md): operator_of on alternative tokens — `and`, `or`, `not_eq`
// and friends.  Implemented: they are operators and map to the same
// enumerator as the symbol, even though the tokens compare unequal by
// spelling (m2/equality-seq-token.C).
static_assert(op(^^{ and }) == op_ampersand_ampersand);
static_assert(op(^^{ bitor }) == op_pipe);
static_assert(op(^^{ not_eq }) == op_exclamation_equals);

// DECIDED (see IMPLEMENTATION_NOTES.md): operator_of on operators that are not one token —
// std::meta::operators also has op_parentheses, op_square_brackets, op_new,
// op_delete, op_array_new, op_array_delete, op_co_await.  No single token
// spells `()`, `[]`, `new[]` or `delete[]`.  Implemented: `new`, `delete`
// and `co_await` map to op_new, op_delete, op_co_await; brackets are
// punctuators only and are rejected by operator_of (m2/token-queries-neg.C).
static_assert(op(^^{ new }) == op_new);
static_assert(op(^^{ delete }) == op_delete);
static_assert(op(^^{ co_await }) == op_co_await);
