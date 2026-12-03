// Converted from gcc/testsuite/g++.dg/decorators/at-runtime-tu.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass -I %S/Inputs %s %S/Inputs/at-runtime-tu2.cc -o %t
// RUN: %t | FileCheck %s
// std::meta::at_runtime in two translation units: the statements of both run (each TU has its own generated variables, with internal linkage)

#include <meta>
#include <cstdio>

int tu_mask = 0;

consteval { std::meta::at_runtime(^^{ tu_mask |= 1; }); }

int main() {
  std::printf("mask %d\n", tu_mask);
  if (tu_mask != 3)
    __builtin_abort();
}
// dg2lit: dg-output, see the CHECK lines at the end

// dg-output of the original test:
// CHECK: mask 3
