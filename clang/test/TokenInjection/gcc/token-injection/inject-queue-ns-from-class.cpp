// Converted from gcc/testsuite/g++.dg/token-injection/inject-queue-ns-from-class.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// P4380R1 §4.1 — queue_injection(ns, ts) called from a consteval block inside a class or function body
// DECISION NEEDED: namespace injection while a class or function body is open
// The paper calls the two-argument overload from annotation hooks only
// (on_complete: the class is complete; on_template_defined), never from a
// consteval block in the middle of a class.  Assumed: allowed; when the block
// finishes, the parser suspends the class (or function) body, injects into
// the namespace, and resumes.  Both overloads share one queue, flushed in
// queue order.

#include <meta>

namespace N {}

struct S {
  int before;
  consteval {
    queue_injection(^^N, ^^{ struct Helper { int v; }; });
    queue_injection(^^{ N::Helper helper; });     // queued after it, so Helper exists
  }
  int after;
};
static_assert(sizeof(S) == 3 * sizeof(int));
static_assert(parent_of(^^N::Helper) == ^^N);

int f() {
  consteval {
    queue_injection(^^N, ^^{ constexpr int from_function = 7; });
    queue_injection(^^{ int local = N::from_function; });
  }
  return local;
}

// From a class template (the block runs at instantiation, §2.1): milestone
// M6; see template-immediate.C.
