// Converted from gcc/testsuite/g++.dg/token-injection/equality-basic.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// XFAIL: *
// clang: a digraph compares equal to its primary spelling ('<:' == '['): the
// token has no digraph flag (T1-DIGRAPH).
// P3294R2 §4.3 — token sequences compare equal iff they hold the same tokens in the same order

#include <meta>

static_assert(^^{ a + b } == ^^{ a + b });
static_assert(^^{ a + b } != ^^{ b + a });
static_assert(^^{ a + b } != ^^{ a + b + });
static_assert(^^{ a } != ^^{ A });
static_assert(^^{ 1 } != ^^{ 1u });        // different types
// Unlike the paper, the spelling of a number is lost: a numeric token is
// its value (see IMPLEMENTATION_NOTES.md).
static_assert(^^{ 0x10 } == ^^{ 16 });
static_assert(^^{ 1.0 } != ^^{ 1 });
static_assert(^^{ 1.0 } != ^^{ 1.0f });
static_assert(^^{ 'a' } != ^^{ 97 });
static_assert(^^{ "a" } != ^^{ L"a" });
static_assert(^^{ "a" } != ^^{ "b" });
static_assert(^^{ int } != ^^{ long });
static_assert(^^{ 12_km "x"_s } == ^^{ 12_km "x"_s });
static_assert(^^{ 12_km } != ^^{ 12_m });
static_assert(^^{ 12_km } != ^^{ 13_km });
static_assert(^^{ "a" } != ^^{ 'a' });
static_assert(^^{ >> } != ^^{ > > });      // one token versus two
// Alternative tokens and digraphs compare by spelling.
static_assert(^^{ and } != ^^{ && });
static_assert(^^{ and } == ^^{ and });
static_assert(^^{ <: } != ^^{ [ });
