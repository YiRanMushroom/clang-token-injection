// Converted from gcc/testsuite/g++.dg/decorators/neg-friend.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// Spec 7.5: decorators on friend declarations of functions and classes.

#include <meta>

using seq = std::meta::token_sequence;
consteval std::meta::decorator_result same(std::meta::info p) { return std::meta::keep(); }

struct HF {
  int v;
  @same friend constexpr int twice(HF h) { return 2 * h.v; }
};
static_assert(twice(HF{2}) == 4);
