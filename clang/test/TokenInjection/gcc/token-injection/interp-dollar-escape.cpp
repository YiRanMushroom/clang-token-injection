// Converted from gcc/testsuite/g++.dg/token-injection/interp-dollar-escape.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// P4380R1 §4.2 — \$e inside a literal is the ordinary identifier `$e` (one that starts with a dollar sign), not an interpolation
// "If you specifically want an identifier which begins with a dollar sign,
// you can escape it like \$e."

#include <meta>

constexpr std::meta::info n = std::meta::reflect_constant(3);

// One identifier token spelled `$n`; nothing is evaluated.
static_assert(^^{ \$n }.size() == 1);
static_assert(token_kind_of(^^{ \$n }[0]) == std::meta::token_kind::identifier);
static_assert(identifier_of(^^{ \$n }[0]) == "$n");
static_assert(^^{ \$n } != ^^{ $n });
static_assert(^^{ \$n } != ^^{ n });

// The name after \$ is not looked up: it need not exist.
static_assert(^^{ \$nothing_declared }.size() == 1);
static_assert(identifier_of(^^{ \$nothing_declared }[0]) == "$nothing_declared");

// Same token as std::meta::id builds from the same spelling.
static_assert(^^{ \$n } == ^^{ \(std::meta::id("$n")) });
static_assert(^^{ \$n } == ^^{ \(std::meta::id("$", "n")) });

// A `$` that is not the first character of an identifier is an ordinary
// identifier character (GCC accepts `$` in identifiers) and needs no escape:
// only a `$` that would START a token is special inside a literal.
static_assert(^^{ a$b }.size() == 1);
static_assert(identifier_of(^^{ a$b }[0]) == "a$b");
static_assert(^^{ a$ }.size() == 1);
static_assert(identifier_of(^^{ a$ }[0]) == "a$");
static_assert(^^{ n$n } != ^^{ n \(n) });

// The escaped identifier continues through later `$` characters.
static_assert(^^{ \$a$b }.size() == 1);
static_assert(identifier_of(^^{ \$a$b }[0]) == "$a$b");

// The escape applies to one token.
static_assert(^^{ \$n $n } == ^^{ \(std::meta::id("$n")) \(n) });

// \( is still the other interpolator; \$ and \( are the only two things a
// backslash may start inside a literal.
static_assert(^^{ \$n \(n) }.size() == 2);
constexpr auto stray = ^^{ \n };   // expected-error {{}}

// DECIDED (see IMPLEMENTATION_NOTES.md): `\$` not followed by an identifier character (`\$ x`,
// `\${e}`) — the paper only shows `\$e`.  Implemented: `\$` alone is the
// identifier `$`; `\${` is that identifier followed by `{`, so the braces
// must still balance as ordinary tokens.
static_assert(^^{ \$ }.size() == 1);
static_assert(identifier_of(^^{ \$ }[0]) == "$");
static_assert(^^{ \${ n } }.size() == 4);

// Outside a literal a backslash before `$` has no meaning.
int \$outside = 0;   // expected-error {{}}
