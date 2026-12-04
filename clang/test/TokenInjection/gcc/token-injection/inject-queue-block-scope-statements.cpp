// Converted from gcc/testsuite/g++.dg/token-injection/inject-queue-block-scope-statements.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection %s -o %t
// RUN: %t
// P4380R1 §2.3 — injecting non-declaration statements into a function body
// §2.3 queues expression statements (`test(...);`) from a consteval block
// inside main: at block scope any statement may be injected.

#include <meta>

int f() {
  int n = 0;
  consteval {
    queue_injection(^^{ n += 1; });
    queue_injection(^^{ for (int i = 0; i < 3; ++i) n += 10; });
    queue_injection(^^{ if (n == 31) { n = 42; } });
  }
  return n;
}

// As in §2.3: one statement queued per loop iteration.
int g() {
  int n = 0;
  consteval {
    for (int i = 1; i <= 4; ++i) {
      queue_injection(^^{ n += \(std::meta::reflect_constant(i)); });
    }
  }
  return n;
}

int main() {
  if (f() != 42) __builtin_abort();
  if (g() != 10) __builtin_abort();
}
