// Converted from gcc/testsuite/g++.dg/decorators/adv-finalize-order.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -Xclang -fdecorators %s -o %t
// RUN: %t
// Adversarial round 1, rule 3: all define_outside results run after the
// on_finalize metafunctions, whatever the order of the decorators.

#include <meta>
using namespace std::meta;

consteval void add_g(info c) { queue_injection(c, ^^{ constexpr int g() const { return 7; } }); }
consteval decorator_result fin(info) { return on_finalize(^^add_g); }
consteval decorator_result use(info c) {
  return define_outside(^^{ constexpr int \(id(identifier_of(c), "_g")) = \(c){}.g(); });
}
@use @fin struct T { };
@fin @use struct U { };
static_assert(T_g == 7 && U_g == 7);

int main() { }
