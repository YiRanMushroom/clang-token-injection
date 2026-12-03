// Converted from gcc/testsuite/g++.dg/decorators/adv-discard-var-unused.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass %s -o %t
// RUN: %t
// Adversarial round 1, rule 2: a discarded variable that nothing refers to
// is neither initialized nor emitted.

#include <meta>
using namespace std::meta;

consteval decorator_result dis(info) { return discard(); }
int counter = 0;
int bump() { return ++counter; }
@dis int gv = bump();
int main() {
  if (counter != 0)
    __builtin_abort ();
}
