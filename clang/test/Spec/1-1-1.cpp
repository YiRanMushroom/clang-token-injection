// recon/spec/behavior.md 1.1, example 1: the literal: any tokens, braces balance, the preprocessor has run.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

#include <meta>
using namespace std::meta;
using seq = token_sequence;

constexpr seq a = ^^{ int x = 1; };        // OK: tokens only, nothing is parsed or looked up
constexpr seq b = ^^{ ) ] not C++ at all };// OK: any tokens; ( ) and [ ] need not balance
constexpr seq c = ^^{ { } };               // OK: braces must balance; the literal ends at the unmatched }
constexpr seq d = ^^{ } };                 // expected-error {{expected ';'}} expected-error {{extraneous closing brace}}
constexpr seq e = ^^ { a };                // OK: whitespace between ^^ and {
#define TWO 2
constexpr seq f = ^^{ TWO };               // OK: == ^^{ 2 }; the preprocessor has already run
constexpr seq g = ^^{ # };                 // expected-error {{stray '#' in program}}
constexpr seq h = ^^{ ^^{ x } };           // OK: the inner literal is just tokens of the outer one
static_assert(^^{ a + b }.size() == 3);    // OK: a literal is a primary-expression

static_assert(a.size() == 5 && b.size() == 7 && c.size() == 2 && e.size() == 1);
static_assert(f == ^^{ 2 });
static_assert(h.size() == 4);
