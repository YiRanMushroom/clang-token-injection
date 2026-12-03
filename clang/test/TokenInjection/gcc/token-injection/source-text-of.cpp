// Converted from gcc/testsuite/g++.dg/token-injection/source-text-of.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fproc-macro -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// source_text_of: the written text of one piece of source, an exception
// otherwise (user decision 2026-12-02); display_string_of for debugging.
// Tokens that come from a preprocessor macro are source too: the text is
// then that of the tokens after preprocessing.
#include <meta>
#include <string_view>
using seq = std::meta::token_sequence;
using namespace std::literals;
using std::meta::source_text_of;
using std::meta::display_string_of;
#define MAX 100
#define TWICE(x) ((x) * 2)
static_assert(source_text_of(^^{ a  +   b /* c */ }) == "a  +   b"sv);
static_assert(source_text_of(^^{ MAX + 1 }) == "100 + 1"sv);
static_assert(source_text_of(^^{ MAX + TWICE(3) }) == "100 +((3) * 2)"sv);
static_assert(source_text_of(^^{ }) == ""sv);
static_assert(display_string_of(^^{ a  +   b }) == "a + b"sv);
static_assert(display_string_of((^^{ a + b })[1]) == "+"sv);
consteval bool throws(seq s) { try { (void) source_text_of(s); } catch (std::meta::exception&) { return true; } return false; }
constexpr seq x = ^^{ x };
static_assert(throws(^^{ a \(x) b }));
static_assert(throws(^^{ a } + ^^{ b }));
static_assert(throws(std::meta::tokenize("a b")));
static_assert(throws(^^{ \(^^int) }));
static_assert(throws(^^{ MAX } + ^^{ + 1 }));
static_assert(!throws(^^{ a b }));
consteval seq text(seq, seq args) { return ^^{ \(std::meta::str_lit(source_text_of(args))) }; }
static_assert(text!(p ->  q) == "p ->  q"sv);
static_assert(text!(MAX) == "100"sv);
constexpr auto bad = source_text_of(^^{ a } + ^^{ b });	// expected-error-re {{uncaught exception of type {{.}}std::meta::exception{{.}}; {{.}}what{{...}}: {{.}}the token sequence is not one piece of source text{{.}}}}
int main() {}
