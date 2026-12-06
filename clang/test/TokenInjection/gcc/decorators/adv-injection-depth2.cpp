// Converted from gcc/testsuite/g++.dg/decorators/adv-injection-depth2.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -fdecorators -fexpansion-depth=3 -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// Adversarial round 1, rule 10: -fexpansion-depth=N allows N levels.
// dg2lit: was { dg-prune-output "in token sequence injected here" }

#include <meta>
using namespace std::meta;

template <int N> struct gen_t {
  consteval decorator_result operator()(info c) const {
    if constexpr (N == 0)
      return keep();
    else
      return define_outside(^^{ @gen<(\(std::meta::reflect_constant(N - 1)))> struct \(id(identifier_of(c), "x")) { }; });	// expected-error {{nested more than 3 deep}}
  }
};
template <int N> constexpr gen_t<N> gen{};

@gen<3> struct A { };		// A, Ax, Axx, Axxx: three levels
static_assert(sizeof(Axxx) == 1);
@gen<4> struct B { };
