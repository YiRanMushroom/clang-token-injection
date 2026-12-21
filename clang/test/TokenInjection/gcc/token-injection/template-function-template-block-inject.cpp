// Converted from gcc/testsuite/g++.dg/token-injection/template-function-template-block-inject.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support %s -o %t
// RUN: %t
// P4380R1 §2.3 — block-scope injection when a function template is instantiated
// DECISION NEEDED: block-scope injection inside a function template.
// P4380R1 shows block-scope injection only in a non-template `main` (§2.3)
// and says nothing about function templates.  Assumed here: a consteval block
// that depends on a template parameter is evaluated, and its queue drained,
// during instantiation, into the instantiated function body.  Names declared
// by such an injection cannot be used by the template's own non-dependent
// code, which was looked up at the definition (the same problem §2.1 notes for
// class templates), so this test uses them only from other injected tokens
// and through objects declared before the block.

#include <meta>

template <class T>
int size_sum() {
  int total = 0;
  consteval {
    queue_injection(^^{ \(^^T) injected{}; });
    queue_injection(^^{ total += sizeof(injected); });
    queue_injection(^^{ static_assert(sizeof(injected) == \(std::meta::reflect_constant(sizeof(T)))); });
  }
  return total;
}

template <int N>
int unrolled(int x) {
  int acc = 0;
  consteval {
    for (int i = 0; i < N; ++i)
      queue_injection(^^{ acc += x * \(std::meta::reflect_constant(i + 1)); });
  }
  return acc;
}

int main() {
  if (size_sum<char>() != 1) __builtin_abort();
  if (size_sum<long long>() != sizeof(long long)) __builtin_abort();
  if (unrolled<0>(5) != 0) __builtin_abort();
  if (unrolled<3>(5) != 30) __builtin_abort();
}
