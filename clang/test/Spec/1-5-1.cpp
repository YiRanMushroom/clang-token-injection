// recon/spec/behavior.md 1.5, example 1: split_commas, source_text_of, display_string_of.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

#include <meta>
#include <gtl/tokens>
using namespace std::meta;
using seq = token_sequence;

static_assert(gtl::split_commas(^^{ a, f(b, c), {d, e} }).size() == 3);           // OK: ( ) [ ] { } protect commas
static_assert(gtl::split_commas(^^{ A<b, c> }).size() == 2);                       // OK: < > are not brackets
static_assert(gtl::split_commas(^^{ A<b, c> }, {.angle_brackets = true}).size() == 1);
static_assert(gtl::split_commas(^^{ }).size() == 0 && gtl::split_commas(^^{ a,,b }).size() == 3);
static_assert(source_text_of(^^{ a  +  b }) == "a  +  b");    // OK: as written, for one stretch of source
constexpr auto bad = source_text_of(^^{ a } + ^^{ b });       // expected-error {{the token sequence is not one piece of source text}}
static_assert(display_string_of(^^{ a + b }).size() > 0);     // OK: for people; spacing not specified
// std::meta::stringize does not exist.
constexpr auto none = std::meta::stringize(^^{ a });          // expected-error {{no member named 'stringize'}}
