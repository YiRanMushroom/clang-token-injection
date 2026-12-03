// Converted from gcc/testsuite/g++.dg/decorators/ctor-member-bodies-set-body.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass %s -o %t
// RUN: %t
// Decorated constructors (ported to set_body, open-entity): the decorator
// of a constructor defined in the class replaces its ctor-initializer and
// body before they are parsed (they name members of the class, parsed at
// the end of the class).  Combination test round 2.

#include <meta>
using namespace std::meta;
consteval decorator_result add1(info p) {
  set_body(p, ^^{ : v(x + 1) {} });
  return keep();
}
struct C2 {
  int v;
  @add1 constexpr C2(int x) : v(x) {}
};
static_assert(C2(1).v == 2);
int main() { C2 c(1); if (c.v != 2) __builtin_abort (); }
