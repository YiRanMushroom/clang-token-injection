// Converted from gcc/testsuite/g++.dg/decorators/adv-discard-var.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass %s -o %t
// RUN: %t
// Adversarial round 1, rule 2 (bug 3; reproducers 11, 11b): a discarded
// variable that generated code refers to is emitted and initialized, with
// internal linkage; a later variable of the same name is another one.

#include <meta>
using namespace std::meta;

consteval decorator_result dis(info) { return discard(); }
consteval decorator_result reader(info v) {
  return define_outside(^^{ int \(id("read_", identifier_of(v)))() { return \(id(identifier_of(v))); } });
}

@dis @reader int gv = 1;
long gv = 2;

int counter = 0;
struct Noisy { int v; Noisy(int x) : v(x) { ++counter; } ~Noisy() { --counter; } };
consteval decorator_result addr(info v) {
  return define_outside(^^{ Noisy* \(id("addr_", identifier_of(v)))() { return &\(id(identifier_of(v))); } });
}
@dis @addr Noisy nv{10};

int main() {
  if (read_gv() != 1 || gv != 2)
    __builtin_abort ();
  Noisy* p = addr_nv();
  if (p->v != 10 || counter != 1)
    __builtin_abort ();
}
