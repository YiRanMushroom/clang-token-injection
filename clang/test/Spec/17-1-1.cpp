// recon/spec/behavior.md 17.1, example 1: gtl::split_top_level and gtl::find_top_level work at bracket depth 0.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify %s

// expected-no-diagnostics
#include <gtl/tokens>
using namespace std::meta;

constexpr token_sequence t = ^^{ f(a, b), [c, d], e => g };
static_assert(gtl::split_top_level(t, ",").size() == 3);        // f(a, b) | [c, d] | e => g
static_assert(gtl::find_top_level(t, "=>") == 14);              // index of the token; t.size() when absent
static_assert(gtl::find_top_level(^^{ (a => b) }, "=>") == 6);  // inside brackets: not found (size 6)

// f(a, b) | [c, d] | e => g
static_assert(gtl::split_top_level(t, ",")[0] == ^^{ f(a, b) });
static_assert(gtl::split_top_level(t, ",")[1] == ^^{ [c, d] });
static_assert(gtl::split_top_level(t, ",")[2] == ^^{ e => g });
// index of the token
static_assert(t.subseq(14, 2) == ^^{ => });
// t.size() when absent
static_assert(t.size() == 17 && gtl::find_top_level(t, ";") == t.size());
static_assert(^^{ (a => b) }.size() == 6);
