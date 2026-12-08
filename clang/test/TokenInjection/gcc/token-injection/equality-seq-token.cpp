// Converted from gcc/testsuite/g++.dg/token-injection/equality-seq-token.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// P4380R1 §4.1 — operator== between two sequences and between a sequence and a single token
// §2: `poem[0] == ^^{ if }`; §3.4: `tok == ^^{ = }`, `tokens[i + 1] != ^^{ > }`;
// §3.12: `lb[-1]` compared through punctuator_of.

#include <meta>

using std::meta::token;
using std::meta::token_sequence;

constexpr auto s = ^^{ if ( x ) };

// sequence == sequence
static_assert(s == ^^{ if (x) });
static_assert(s != ^^{ if (y) });
static_assert(s != ^^{ if (x) ; });
static_assert(^^{ } == token_sequence());

// sequence == token (member), and the reversed form the examples use
static_assert(^^{ if } == s[0]);
static_assert(s[0] == ^^{ if });
static_assert(s[1] != ^^{ if });
static_assert(^^{ if } != s[1]);

// A token equals a sequence only when that sequence has exactly that one token.
static_assert(!(s[0] == ^^{ }));
static_assert(!(s[0] == ^^{ if if }));
static_assert(!(s[0] == s));
static_assert(s.subseq(0, 1) == s[0]);
static_assert(token_sequence{s[2]} == s[2]);

// Tokens made by the library compare like written ones.
static_assert(std::meta::id("x") == ^^{ x });
static_assert(^^{ x } == std::meta::id("x"));
static_assert(std::meta::id("x") != ^^{ y });
static_assert(std::meta::str_lit("a", "b") == ^^{ "ab" });

// Token equality (the paper provides `==` but never says what makes two
// tokens equal): same kind and same spelling, except that GCC's lexer turns
// a number into its value, so the spelling of a number is lost.  Source
// position never matters.
static_assert(^^{ 1 } != ^^{ 1u });
static_assert(^^{ 0x10 } == ^^{ 16 });
static_assert(^^{ and } == ^^{ && });   // clang: R1, the token it stands for
static_assert(^^{ a   +   b } == ^^{ a+b });
static_assert(^^{ a /* c */ b } == ^^{ a b });

// Equality of artificial tokens — an entity token from
// `\(info)` and a value token from `\(value)` have no spelling.  Assumed
// here: entity tokens are equal iff the reflections are equal; value tokens
// are equal iff same type and same value; neither equals any written token.
static_assert(^^{ \(^^int) } == ^^{ \(^^int) });
static_assert(^^{ \(^^int) } != ^^{ \(^^long) });
static_assert(^^{ \(^^int) } != ^^{ int });           // the type, not the keyword (§2)
static_assert(^^{ \(std::meta::reflect_constant(16)) } == ^^{ \(std::meta::reflect_constant(8 + 8)) });
static_assert(^^{ \(std::meta::reflect_constant(16)) } != ^^{ \(std::meta::reflect_constant(16u)) });
static_assert(^^{ \(std::meta::reflect_constant(16)) } != ^^{ 16 });               // "not an integer literal" (§2)

// token == token — §4.1 declares no comparison between two tokens (every
// example compares a token with a sequence or goes through token_kind_of /
// punctuator_of).  `token` is a class here and has an `==` that agrees with
// the sequence comparison.
static_assert(s[0] == s[0]);
static_assert(s[0] != s[1]);
static_assert((^^{ x y x })[0] == (^^{ x y x })[2]);
static_assert(std::meta::id("x") == (^^{ x })[0]);
