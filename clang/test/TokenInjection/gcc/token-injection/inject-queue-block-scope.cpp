// Converted from gcc/testsuite/g++.dg/token-injection/inject-queue-block-scope.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection %s -o %t
// RUN: %t
// P4380R1 §2.3 — queue_injection from a block-scope consteval block injects into the function body

#include <meta>

int f(int a) {
  int total = a;
  consteval {
    queue_injection(^^{ int local = 10; });
    queue_injection(^^{ static_assert(sizeof(local) == sizeof(int)); });
  }
  total += local;          // the injected declaration is in scope after the block
  {
    consteval { queue_injection(^^{ int local = 100; }); }   // shadows, in the inner block
    total += local;
  }
  return total + local;
}

int main() {
  if (f(1) != 121) __builtin_abort();
}
