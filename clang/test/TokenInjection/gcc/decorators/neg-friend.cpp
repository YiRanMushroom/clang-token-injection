// Converted from gcc/testsuite/g++.dg/decorators/neg-friend.C by dg2lit.py
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fmetaclass -fsyntax-only -verify -verify-ignore-unexpected=note %s
// Decorators on friend declarations are not implemented: a clear error, and
// the declaration is parsed without them (combination test round 2).

#include <meta>

using seq = std::meta::token_sequence;
consteval seq same(std::meta::info p) { return declaration_tokens_of(p); }

struct HF {
  int v;
  @same friend constexpr int twice(HF h) { return 2 * h.v; } // expected-error {{decorators on friend declarations are not implemented yet}}
};
static_assert(twice(HF{2}) == 4);
