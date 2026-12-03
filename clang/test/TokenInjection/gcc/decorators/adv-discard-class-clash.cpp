// Converted from gcc/testsuite/g++.dg/decorators/adv-discard-class-clash.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass %s -o %t
// RUN: %t
// Adversarial round 1, rule 1 (bug 1; reproducer 09): a discarded class
// whose generated code defines its key function and creates objects of it,
// then a new class of the same name with a key function: two vtables,
// two key functions, no clash.

#include <meta>
using namespace std::meta;

consteval decorator_result dis(info) { return discard(); }
consteval decorator_result gen(info c) {
  return define_outside(^^{
      using Old_K = \(c);
      int Old_K::kf() { return 1; }
      Old_K* make_old() { return new Old_K; }
    });
}
@dis @gen struct K { virtual int kf(); int v = 1; };

struct K { virtual int kf(); long w = 2; };
int K::kf() { return 2; }

int main() {
  K* n = new K;
  auto* o = make_old();
  if (o->kf() != 1 || n->kf() != 2 || o->v != 1 || n->w != 2)
    __builtin_abort ();
}
