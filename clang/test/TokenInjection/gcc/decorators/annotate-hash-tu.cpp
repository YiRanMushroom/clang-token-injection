// Converted from gcc/testsuite/g++.dg/decorators/annotate-hash-tu.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass -I %S/Inputs %s %S/Inputs/annotate-hash-tu2.cc -o %t
// RUN: %t | FileCheck %s
// annotate and query-driven completion, two translation units: one completes Box<long> itself, the other only uses std::hash<Box<long>> on a reference; both select the annotation-keyed partial specialization and agree

#include "annotate-hash.h"
#include <cstdio>

int main() {
  Box<long> b{4, 1};
  std::size_t here = std::hash<Box<long>>{}(b);
  std::size_t there = tu2(b);
  std::printf("%zu %zu\n", here, there);
  if (here != 42 || there != here)
    __builtin_abort();
}
// dg2lit: dg-output, see the CHECK lines at the end

// dg-output of the original test:
// CHECK: 42 42
