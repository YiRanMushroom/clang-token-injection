// Converted from gcc/testsuite/g++.dg/token-injection/interp-tokens-basic.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// P3294R2 §4.2 — \tokens(e) expands another (possibly empty) token sequence in place

#include <meta>

constexpr auto args = ^^{ a, b, c };
static_assert(^^{ T{\tokens(args)} } == ^^{ T{a, b, c} });

constexpr auto none = ^^{ };
static_assert(^^{ T{\tokens(none)} } == ^^{ T{} });

// e is an arbitrary constant expression of type token_sequence, including a call.
consteval std::meta::token_sequence wrap(std::meta::token_sequence inner) { return ^^{ ( \tokens(inner) ) }; }
static_assert(^^{ f \tokens(wrap(wrap(args))) } == ^^{ f ( ( a, b, c ) ) });

// The spliced sequence may itself be unbalanced in ( ) and [ ].
constexpr auto open = ^^{ f( };
constexpr auto close = ^^{ ) };
static_assert(^^{ \tokens(open) 1 \tokens(close) } == ^^{ f(1) });

// `+` between literals inside a literal is just a token (paper §4.2).
static_assert(^^{ T{ } + args + ^^{ } } != ^^{ T{a, b, c} });
