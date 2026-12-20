// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fsyntax-only -verify %s
// expected-no-diagnostics
//
// Spec 16d: a static block is run-time code. A consteval call in a static
// block of a namespace or a block is a constant expression where it is
// written, as in any function that does not escalate: the block does not
// become consteval.

consteval int five() { return 5; }

int a = 0;
static { a = five(); }

void f() {
  int x = 0;
  static { x = five(); }
}

template <class T> void g() {
  static { a = five() + sizeof(T); }
}
template void g<int>();

struct S {
  static { a = five(); }
};
