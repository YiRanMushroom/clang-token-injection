// Converted from gcc/testsuite/g++.dg/decorators/static-member-inline.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -Xclang -fdecorators %s -o %t
// RUN: %t
// A decorated inline static data member with an initializer in a class
// that is not a template (with prototypes: the prototype in the reserved
// class was an ICE in varpool_node::get from c_parse_final_cleanups; on the
// open entity the decorator runs on the real member, emitted as usual).

#include <meta>

consteval std::meta::decorator_result same(std::meta::info) { return std::meta::keep(); }

struct S { @same static constexpr int m = 1; };
struct T { @same static inline int m = 2; };
struct U { @same static inline int unused = 3; };

int main() {
  if (S::m != 1 || T::m != 2)
    __builtin_abort ();
  const int *p = &T::m;
  if (*p != 2)
    __builtin_abort ();
}
