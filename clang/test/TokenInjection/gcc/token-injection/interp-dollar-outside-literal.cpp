// Converted from gcc/testsuite/g++.dg/token-injection/interp-dollar-outside-literal.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// P4380R1 §4.2 — `$` is special only inside a token sequence literal; everywhere else it keeps its existing meaning as an identifier character
// "$ is a valid character to use in an identifier — so we would have to
// special case single $ in the lexer when inside of a token sequence."

#include <meta>

// Ordinary code: `$` in identifiers as GCC has always accepted it
// (-fdollars-in-identifiers is the default on this target).
constexpr int $x = 1;
constexpr int a$b = 2;
constexpr int $ = 3;
constexpr int $$ = 4;
static_assert($x + a$b + $ + $$ == 10);

struct $S { int $m; };
static_assert($S{5}.$m == 5);

#define $M(v) (v + 1)
static_assert($M(1) == 2);

// Inside the EXPRESSION of an interpolation we are back in ordinary code:
// `$x` there is the variable, not a nested interpolation.
static_assert(^^{ \(std::meta::reflect_constant($x)) } == ^^{ \(std::meta::reflect_constant(1)) });
static_assert(^^{ ${std::meta::reflect_constant($x + $)} } == ^^{ \(std::meta::reflect_constant(4)) });
static_assert(^^{ ${std::meta::reflect_constant($S{6}.$m)} } == ^^{ \(std::meta::reflect_constant(6)) });

// Inside the literal itself, `$x` is an interpolation of the variable `$x`?
// No: the `$` starts the interpolation and the identifier is `x`.
constexpr std::meta::info x = std::meta::reflect_constant(100);
static_assert(^^{ $x } == ^^{ \(x) });
static_assert(^^{ $x } != ^^{ \(std::meta::reflect_constant($x)) });
// To interpolate the variable named `$x` use braces; to write its name as a
// token use the escape.
static_assert(^^{ ${std::meta::reflect_constant($x)} } == ^^{ \(std::meta::reflect_constant(1)) });
static_assert(identifier_of(^^{ \$x }[0]) == "$x");

// A preprocessor macro whose name starts with `$` is expanded before any
// literal exists (`$M` is one pp-identifier), so it can hijack `$M` inside a
// literal.  Not asserted here.

// A lone `$` inside a literal — followed by whitespace or a punctuator other
// than `{` — is an error; the identifier `$` must be written `\$`.
constexpr auto lone1 = ^^{ $ };        // expected-error {{}}
constexpr auto lone2 = ^^{ a $ b };    // expected-error {{}}
constexpr auto lone3 = ^^{ $ (x) };    // expected-error {{}}
constexpr auto lone4 = ^^{ $ {x} };    // expected-error {{}}
static_assert(^^{ \$ }.size() == 1);

// `$$x` inside a literal: an identifier token is split at every `$`, so
// this is an interpolation with an empty name followed by `$x`.  The
// variable named `$x` is interpolated with `${$x}`.
constexpr auto dollar_dollar = ^^{ $$x };   // expected-error {{expected an identifier after '$'}}

// A string or character literal inside a token sequence is one token; a `$`
// in it is just a character.
static_assert(^^{ "$x" }.size() == 1);
static_assert(^^{ '$' }.size() == 1);
static_assert(^^{ "${x}" } == ^^{ \(std::meta::str_lit("${x}")) });

// Flag off: with -ftoken-injection disabled there is no literal and hence no
// place where `$` is special; that is covered by m1/flag-off.C.
