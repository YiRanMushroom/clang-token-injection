// Converted from gcc/testsuite/g++.dg/decorators/adv-discard-overload.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass %s -o %t
// RUN: %t
// Adversarial round 1 (reproducers 19b, 31b), rule 1: discarding one
// function of an overload set leaves the others; a discarded extern "C"
// function gets a symbol of its own too.

#include <meta>
using namespace std::meta;

consteval decorator_result dis(info) { return discard(); }
consteval decorator_result caller(info f) {
  return define_outside(^^{ int \(id("call_", identifier_of(f)))(long x) { return \(id(identifier_of(f)))(x); } });
}

int g(int x) { return x; }
@dis @caller int g(long) { return 100; }
int r1 = g(1);
int r2 = g(1L);			// g(int), by conversion

extern "C" {
  @dis @caller int cfun(long x) { return (int) x + 1; }
  int cfun(long x) { return (int) x + 2; }
}

int main() {
  if (r1 != 1 || r2 != 1 || call_g(5) != 100)
    __builtin_abort ();
  if (call_cfun(1) != 2 || cfun(1) != 3)
    __builtin_abort ();
}
