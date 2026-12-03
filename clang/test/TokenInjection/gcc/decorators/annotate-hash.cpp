// Converted from gcc/testsuite/g++.dg/decorators/annotate-hash.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass -I %S/Inputs %s -o %t
// RUN: %t | FileCheck %s
// annotate and query-driven completion: std::hash of a decorated class template through one generic constrained partial specialization; works whichever is used first (the class, std::hash of it, a container that names std::hash of it), because the constraint queries annotations_of, which completes the specialization, whose decorator annotates it and adds a hidden friend

#include "annotate-hash.h"
#include <unordered_set>
#include <cstdio>

std::size_t tu2(const Box<long>& b) { return std::hash<Box<long>>{}(b); }

// (a) Box<int> completed first.
std::size_t a() { Box<int> b{1, 2}; return std::hash<Box<int>>{}(b); }
// (b) std::hash<Box<long>> named before Box<long> is instantiated.
std::size_t b() { return std::hash<Box<long>>{}(Box<long>{1, 2}); }
// (c) inside a function template's instantiation.
template <class T> std::size_t c(T x) { Box<T> bx{x, 3}; return std::hash<Box<T>>{}(bx); }
std::size_t cc = c<short>(2);
// A plain class with the same decorator.
@hashable struct Plain { int v; int w; };
std::size_t p() { return std::hash<Plain>{}(Plain{1, 2}); }
// (d) declared first, used later.
std::unordered_set<Box<unsigned>> s;

static_assert(std::meta::annotations_of(^^Box<char>).size() == 1);

int main() {
  s.insert(Box<unsigned>{4, 5});
  s.insert(Box<unsigned>{4, 5});
  std::printf("%zu %zu %zu %zu %zu %zu\n", a(), b(), cc, s.size(),
              s.hash_function()(Box<unsigned>{4, 5}), p());
  if (a() != 13 || b() != 13 || cc != 24 || s.size() != 1 || p() != 13
      || s.hash_function()(Box<unsigned>{4, 5}) != 46)
    __builtin_abort();
}
// dg2lit: dg-output, see the CHECK lines at the end

// dg-output of the original test:
// CHECK: 13 13 24 1 46 13
