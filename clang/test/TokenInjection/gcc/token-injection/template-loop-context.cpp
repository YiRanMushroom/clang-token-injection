// Converted from gcc/testsuite/g++.dg/token-injection/template-loop-context.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support %s -o %t
// RUN: %t
// M6 — break, continue and case labels in statements injected when a function template is instantiated: the loop and switch context of the consteval block is the one it had in the template

#include <meta>

// break and continue in a loop of the template.
template <class T> int first_over(T limit) {
  int seen = 0;
  for (int i = 0; ; ++i) {
    consteval { queue_injection(^^{ if (i % 2) continue; }); }
    ++seen;
    consteval { queue_injection(^^{ if (i > limit) break; }); }
  }
  return seen;
}

// case and default labels in a switch of the template.
template <int N> int pick(int k) {
  switch (k) {
    consteval {
      for (int i = 0; i < N; ++i)
	queue_injection(^^{ case \(std::meta::reflect_constant(i)): return \(std::meta::reflect_constant(i * 10)); });
      queue_injection(^^{ default: return -1; });
    }
  }
}

// A switch inside a loop: break leaves the switch, continue the iteration.
template <class T> int mixed(T n) {
  int r = 0;
  for (T i = 0; i < n; ++i) {
    switch (i) {
    case 0:
      consteval { queue_injection(^^{ r += 1; break; }); }
    case 1:
      consteval { std::meta::queue_injection(^^{ r += 10; continue; }); }
    default:
      r += 100;
    }
    r += 1000;
  }
  return r;
}

// Outside a loop the statements are still rejected; see template-neg.C.

int main() {
  // i = 0 seen, 1 skipped, 2 seen, 3 skipped, 4 seen and 4 > 3 breaks.
  if (first_over(3) != 3) __builtin_abort();
  if (pick<3>(0) != 0 || pick<3>(2) != 20 || pick<3>(3) != -1) __builtin_abort();
  // i = 0: 1 + 1000; i = 1: 10; i = 2: 100 + 1000.
  if (mixed(3) != 2111) __builtin_abort();
}
