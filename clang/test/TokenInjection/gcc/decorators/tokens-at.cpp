// Converted from gcc/testsuite/g++.dg/decorators/tokens-at.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -fdecorators -fproc-macro -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// '@' is a token of token sequence literals and of tokenize, so macros,
// injections and decorators can produce decorated declarations
// (combination test, 2026-12-02).
#include <meta>
using seq = std::meta::token_sequence;
using std::meta::info;

consteval std::meta::decorator_result with_deco(info) {
  return std::meta::add_members(^^{ int deco = 7; });
}

static_assert((^^{ @ }).size() == 1);
static_assert(std::meta::tokenize("@f struct S { };").size() == 7);
static_assert(std::meta::tokenize("@")[0] == (^^{ @ })[0]);

// A literal injected at namespace scope: the decorator is applied.
consteval { std::meta::queue_injection(^^{ @with_deco struct S1 {}; }); }
static_assert(S1{}.deco == 7);
// From tokenize.
consteval { std::meta::queue_injection(std::meta::tokenize("@with_deco struct S2 {};")); }
static_assert(S2{}.deco == 7);
// From a macro.
consteval seq decorated(seq, seq name) { return ^^{ @with_deco struct \(name) {}; }; } consteval decorated!(...) = decorated;
decorated!(S3)
static_assert(S3{}.deco == 7);
// From a decorator: a decorated member it adds, a decorated declaration it
// defines outside.
consteval std::meta::decorator_result again(info cls) {
  return std::meta::add_members(^^{ @with_deco struct Nested {}; })
	   .with_next(std::meta::define_outside
		      (^^{ @with_deco struct \(std::meta::id(identifier_of(cls), "_out")) {}; }));
}
@again struct S4 { };
static_assert(S4::Nested{}.deco == 7);
static_assert(S4_out{}.deco == 7);
