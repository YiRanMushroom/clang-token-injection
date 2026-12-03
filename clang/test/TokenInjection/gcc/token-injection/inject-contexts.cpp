// Converted from gcc/testsuite/g++.dg/token-injection/inject-contexts.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection %s -o %t
// RUN: %t
// P4380R1 §4.1 — queue_injection in less common contexts: a member function body defined in its class, a local class, a lambda body, a namespace injection that defines a class with member functions while another class is open

#include <meta>

namespace N {}

struct A {
  int m = 3;
  // The body is parsed when A is complete, from saved tokens.
  int f() {
    consteval { queue_injection(^^{ int local = m + later(); }); }
    return local;
  }
  int later() { return 4; }

  // A class with member functions injected into N while A is open: it is
  // complete, bodies included, before A goes on.
  consteval {
    queue_injection(^^N, ^^{
      struct Helper {
	int v = 5;
	int get() const { return v + extra(); }
	static int extra() { return 1; }
      };
      inline int helper_fn() { return Helper().get(); }
    });
    queue_injection(^^{ N::Helper h; int g() { return h.get() + N::helper_fn(); } });
  }
};

int local_class() {
  struct L {
    consteval { queue_injection(^^{ int x = 8; int twice() { return 2 * x; } }); }
  };
  return L().twice();
}

int in_lambda() {
  auto l = [](int a) {
    consteval { queue_injection(^^{ a += 1; int b = a * 2; }); }
    return b;
  };
  return l(4);
}

int after_block() {
  int n = 0;
  if (n == 0)
    consteval { queue_injection(^^{ n = 1; }); }
  {
    consteval { queue_injection(^^{ n += 1; }); }
  }
  return n;
}

extern "C" {
  consteval { queue_injection(^^{ int c_linkage_fn(void) { return 9; } }); }
}

// The last tokens of the file are a consteval block.
namespace Last { int value(); }

int main() {
  A a;
  if (a.f() != 7) __builtin_abort();
  if (a.g() != 12) __builtin_abort();
  if (local_class() != 16) __builtin_abort();
  if (in_lambda() != 10) __builtin_abort();
  if (after_block() != 2) __builtin_abort();
  if (c_linkage_fn() != 9) __builtin_abort();
  if (Last::value() != 11) __builtin_abort();
}

namespace Last {
  consteval { queue_injection(^^{ int value() { return 11; } }); }
}
consteval { queue_injection(^^::, ^^{ int very_last = 0; }); }
