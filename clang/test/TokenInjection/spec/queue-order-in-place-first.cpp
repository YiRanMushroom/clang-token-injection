// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify %s
// expected-no-diagnostics

// Spec 2.2: both forms of queue_injection take effect in the order of the
// calls, in a class and in a function as at namespace scope: tokens queued
// in place before an injection into a namespace are parsed first (review A3).

#include <meta>
using namespace std::meta;

namespace A {}

struct Host {
  consteval {
    queue_injection(^^{ struct Inner { int v; }; });
    queue_injection(^^A, ^^{ constexpr int k = sizeof(Host::Inner); });
    queue_injection(^^{ int after = A::k; });
  }
};
static_assert(A::k == sizeof(int));
static_assert(sizeof(Host::Inner) == sizeof(int));

namespace B {}
int f() {
  consteval {
    queue_injection(^^{ int local = 4; });
    queue_injection(^^B, ^^{ constexpr int m = 5; });
    queue_injection(^^{ local += B::m; });
  }
  return local;
}

namespace C {}
consteval {
  queue_injection(^^{ constexpr int top = 6; });
  queue_injection(^^C, ^^{ constexpr int n = top + 1; });
}
static_assert(C::n == 7);
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify %s
