// Converted from gcc/testsuite/g++.dg/decorators/void-order-tu.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass -Xclang -fdecorator-eager-instantiation -I %S/Inputs %s %S/Inputs/void-order-tu2.cc -o %t
// RUN: %t | FileCheck %s
// Instantiation order for void decorators, two translation units: one completes Box<long> itself, the other only uses std::hash<Box<long>>; both use the injected specialization

#include "void-order-tu.h"
#include <cstdio>

int main() {
  Box<long> b{4};
  std::size_t here = std::hash<Box<long>>{}(b) + hash_of(b);
  std::size_t there = tu2(b);
  std::printf("%zu %zu\n", here, there);
  if (here != 82 || there != here)
    __builtin_abort();
}
// dg2lit: dg-output, see the CHECK lines at the end

// dg-output of the original test:
// CHECK: 82 82
