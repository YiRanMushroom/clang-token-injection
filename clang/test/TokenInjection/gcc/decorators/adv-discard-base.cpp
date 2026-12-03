// Converted from gcc/testsuite/g++.dg/decorators/adv-discard-base.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass %s -o %t
// RUN: %t
// Adversarial round 1 (reproducer 32), rules 1 and 13: a discarded class
// is still a class: one derives from it through an alias (its on_derived
// hook runs), also a new class of the same name.

#include <meta>
using namespace std::meta;

consteval decorator_result mark(info d) { return add_members(^^{ static constexpr bool marked = true; }); }
consteval decorator_result root(info) { return on_derived(^^mark); }
consteval decorator_result alias_old(info c) {
  return define_outside(^^{ using Old_B = \(c); }).with_next(discard());
}
@alias_old @root struct B { int v = 1; virtual int f() { return v; } };
struct D : Old_B { };
static_assert(D::marked);
struct B : Old_B { int w = 2; int f() override { return v + w; } };
static_assert(B::marked);

int main() {
  B b;
  Old_B& o = b;
  if (b.v + b.w != 3 || o.f() != 3 || D{}.f() != 1)
    __builtin_abort ();
}
