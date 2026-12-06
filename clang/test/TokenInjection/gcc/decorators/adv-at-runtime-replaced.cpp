// Converted from gcc/testsuite/g++.dg/decorators/adv-at-runtime-replaced.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass %s -o %t
// RUN: %t
// Adversarial round 1, rule 11 (bug 10; reproducer 27): at_runtime
// registered by the decorators of members of a replaced class is dropped
// with the class.  That of the class's own decorators stays.

#include <meta>
using namespace std::meta;

int member_runs = 0, class_runs = 0;
consteval decorator_result reg(info m) {
  at_runtime(^^{ ++member_runs; });
  return keep();
}
consteval decorator_result creg(info) {
  at_runtime(^^{ ++class_runs; });
  return keep();
}
consteval decorator_result rep(info c) { return replace(^^{ struct \(id(identifier_of(c))) { char only; }; }); }

@creg @rep struct R {
  @reg int a;
  struct In { @reg int b; };
  int c[10];
};

struct Kept { @reg int k; };

int main() {
  if (member_runs != 1 || class_runs != 1 || sizeof(R) != 1)
    __builtin_abort ();
}
