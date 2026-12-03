// Converted from gcc/testsuite/g++.dg/token-injection/token-queries-neg.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// P4380R1 §4.1 — identifier_of / operator_of / punctuator_of on a token of the wrong kind
// §4.1 only comments the requirement: "must be an identifier", "must be an
// operator", "must be a punctuator".
// DECIDED (see IMPLEMENTATION_NOTES.md): how wrong-kind token queries fail — not stated.  Assumed
// here: like the P2996 queries, they throw std::meta::exception, so an
// uncaught failure makes the evaluation non-constant and a caught one can be
// handled during constant evaluation.

#include <meta>

using std::meta::token_sequence;

constexpr auto ident = ^^{ name };
constexpr auto kw    = ^^{ return };
constexpr auto lit   = ^^{ 42 };
constexpr auto str   = ^^{ "name" };
constexpr auto plus  = ^^{ + };
constexpr auto paren = ^^{ ( };
constexpr auto semi  = ^^{ ; };
constexpr auto ent   = ^^{ \(^^int) };

// TODO(diag): the errors are "not a constant expression" at the initializer,
// with a note naming the uncaught exception.

// identifier_of: identifiers only.
constexpr auto a1 = identifier_of(kw[0]);     // expected-error {{}}
constexpr auto a2 = identifier_of(lit[0]);    // expected-error {{}}
constexpr auto a3 = identifier_of(str[0]);    // expected-error {{}}
constexpr auto a4 = identifier_of(plus[0]);   // expected-error {{}}
constexpr auto a5 = identifier_of(ent[0]);    // expected-error {{}}

// operator_of: operator tokens only.
constexpr auto b1 = operator_of(ident[0]);    // expected-error {{}}
constexpr auto b2 = operator_of(lit[0]);      // expected-error {{}}
constexpr auto b3 = operator_of(kw[0]);       // expected-error {{}}
constexpr auto b4 = operator_of(paren[0]);    // expected-error {{}}
constexpr auto b5 = operator_of(semi[0]);     // expected-error {{}}

// punctuator_of: punctuators only.
constexpr auto c1 = punctuator_of(ident[0]);  // expected-error {{}}
constexpr auto c2 = punctuator_of(kw[0]);     // expected-error {{}}
constexpr auto c3 = punctuator_of(lit[0]);    // expected-error {{}}
constexpr auto c4 = punctuator_of(ent[0]);    // expected-error {{}}

// The failure can be caught and turned into a value.
consteval bool has_identifier(std::meta::token t) {
  try {
    (void) identifier_of(t);
    return true;
  } catch (std::meta::exception const&) {
    return false;
  }
}
static_assert(has_identifier(ident[0]));
static_assert(!has_identifier(kw[0]));
static_assert(!has_identifier(lit[0]));

// token_kind_of never fails: every token has a kind.
static_assert(token_kind_of(ent[0]) == token_kind_of(ent[0]));
static_assert(token_kind_of(semi[0]) == std::meta::token_kind::punctuator);

// The queries take a token, not a sequence: a one-token sequence does not convert.
constexpr auto d1 = token_kind_of(ident);     // expected-error {{}}
constexpr auto d2 = punctuator_of(semi);      // expected-error {{}}
