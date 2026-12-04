// Converted from gcc/testsuite/g++.dg/token-injection/token-kind.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// P4380R1 §4.1 — token_kind_of(token) classifies a token: identifier, keyword, literal, punctuator, annotation, unknown
// Used by §3.4 (`== token_kind::identifier`), §3.6 and §3.12 (`== token_kind::punctuator`).

#include <meta>
#include <type_traits>

using std::meta::token_kind;
using std::meta::token_sequence;

// enum class token_kind { identifier, keyword, literal, punctuator, annotation, unknown };
static_assert(std::is_scoped_enum_v<token_kind>);
static_assert(std::is_same_v<decltype(token_kind_of((^^{ a })[0])), token_kind>);
static_assert(token_kind::identifier != token_kind::keyword
              && token_kind::keyword != token_kind::literal
              && token_kind::literal != token_kind::punctuator
              && token_kind::punctuator != token_kind::annotation
              && token_kind::annotation != token_kind::unknown);

consteval token_kind kind(token_sequence one) { return token_kind_of(one[0]); }

// identifier
static_assert(kind(^^{ x }) == token_kind::identifier);
static_assert(kind(^^{ _1 }) == token_kind::identifier);
static_assert(kind(^^{ std }) == token_kind::identifier);
static_assert(kind(^^{ final }) == token_kind::identifier);       // contextual: an identifier
static_assert(kind(^^{ override }) == token_kind::identifier);
static_assert(kind(^^{ module }) == token_kind::identifier);
static_assert(token_kind_of(std::meta::id("p", 0)) == token_kind::identifier);

// keyword
static_assert(kind(^^{ if }) == token_kind::keyword);
static_assert(kind(^^{ int }) == token_kind::keyword);
static_assert(kind(^^{ this }) == token_kind::keyword);
static_assert(kind(^^{ consteval }) == token_kind::keyword);
static_assert(kind(^^{ new }) == token_kind::keyword);
static_assert(kind(^^{ true }) == token_kind::keyword);
static_assert(kind(^^{ nullptr }) == token_kind::keyword);

// literal
static_assert(kind(^^{ 42 }) == token_kind::literal);
static_assert(kind(^^{ 1.5e3f }) == token_kind::literal);
static_assert(kind(^^{ "s" }) == token_kind::literal);
static_assert(kind(^^{ u8"s" }) == token_kind::literal);
static_assert(kind(^^{ 42_km }) == token_kind::literal);           // user-defined literal
static_assert(token_kind_of(std::meta::str_lit("a")) == token_kind::literal);
static_assert(kind(std::meta::tokenize(7, "ull")) == token_kind::literal);

// punctuator: brackets, separators and every operator symbol.  There is no
// `operator` kind; operator_of() works on a subset of these.
static_assert(kind(^^{ ( }) == token_kind::punctuator);
static_assert(kind(^^{ ] }) == token_kind::punctuator);
static_assert(kind(^^{ , }) == token_kind::punctuator);
static_assert(kind(^^{ ; }) == token_kind::punctuator);
static_assert(kind(^^{ :: }) == token_kind::punctuator);
static_assert(kind(^^{ ... }) == token_kind::punctuator);
static_assert(kind(^^{ + }) == token_kind::punctuator);
static_assert(kind(^^{ <=> }) == token_kind::punctuator);
static_assert(kind(^^{ ->* }) == token_kind::punctuator);
static_assert(kind(^^{ ^^ }) == token_kind::punctuator);
constexpr auto braces = ^^{ { } };
static_assert(token_kind_of(braces[0]) == token_kind::punctuator);
static_assert(token_kind_of(braces[1]) == token_kind::punctuator);

// The §3.6 test: is the first token of the pattern an identifier?
consteval bool starts_with_identifier(token_sequence pattern) {
  return token_kind_of(pattern[0]) == std::meta::token_kind::identifier;
}
static_assert(starts_with_identifier(^^{ x++ }));
static_assert(!starts_with_identifier(^^{ -x }));

// The poem of §2: "15 keywords and a comma".
// Kind of alternative tokens — `or`, `bitor`, `and` are spelled like
// keywords but are alternative spellings of punctuators ([lex.digraph]); the
// paper counts them among the "15 keywords".  They are token_kind::keyword,
// following the paper's prose; operator_of and punctuator_of still work on
// them.
static_assert(kind(^^{ or }) == token_kind::keyword);
static_assert(kind(^^{ bitor }) == token_kind::keyword);
static_assert(kind(^^{ and }) == token_kind::keyword);
static_assert(kind(^^{ || }) == token_kind::punctuator);

// Kind of artificial tokens — §4.1 lists `annotation`
// without saying what it is.  Here it is the kind of the artificial
// tokens that interpolation creates (an entity token from `\(info)`, a value
// token from `\(value)`), after clang's "annotation tokens".  The alternative
// reading (the tokens of an `[[=...]]` annotation) has nothing to attach to.
static_assert(kind(^^{ \(^^int) }) == token_kind::annotation);
static_assert(kind(^^{ \(^^std::meta::token_sequence) }) == token_kind::annotation);
static_assert(kind(^^{ \(std::meta::reflect_constant(42)) }) == token_kind::annotation);     // "not an integer literal"
static_assert(kind(^^{ \(std::meta::reflect_constant(42)) }) != token_kind::literal);
// Interpolated tokens / operators / punctuators are the real token.
static_assert(kind(^^{ \(std::meta::operators::op_plus) }) == token_kind::punctuator);
static_assert(kind(^^{ \(std::meta::id("x")) }) == token_kind::identifier);

// What token_kind::unknown covers is not stated.  Here: whatever is none of
// the above.  A stray `@` or backquote is rejected by GCC's lexer before a
// literal can capture it, so the only such token is the backslash of an
// interpolator that belongs to a nested literal.
constexpr auto nested = ^^{ ^^{ \(x) } };
static_assert(token_kind_of(nested[2]) == token_kind::unknown);
static_assert(token_kind_of(nested[0]) == token_kind::punctuator);
