// Converted from gcc/testsuite/g++.dg/decorators/set-body-wrap.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass -Xclang -ftoken-reflections %s -o %t
// RUN: %t
// std::meta::set_body: a decorator wraps the body of the function it is
// on (the old body from body_tokens_of, before the call), at namespace
// scope, out of class, in the class (the body waits for the end of the
// class), for a static member function and an operator; two wrapping
// decorators nest.

#include <meta>

using info = std::meta::info;
using namespace std::meta;

int log_count = 0;
char order[16];
int order_n = 0;

consteval decorator_result logged(info f) {
  auto old = body_tokens_of(function_body_of(f));
  set_body(f, ^^{ { ++log_count; \tokens(old) } });
  return keep();
}

consteval decorator_result mark_a(info f) {
  auto old = body_tokens_of(function_body_of(f));
  set_body(f, ^^{ { order[order_n++] = 'a'; \tokens(old) } });
  return keep();
}

consteval decorator_result mark_b(info f) {
  auto old = body_tokens_of(function_body_of(f));
  set_body(f, ^^{ { order[order_n++] = 'b'; \tokens(old) } });
  return keep();
}

@logged int add(int a, int b) { return a + b; }

struct S {
  int v = 3;
  @logged int get() const { return v; }
  @logged static int twice(int x) { return 2 * x; }
  @logged bool operator==(const S &o) const { return v == o.v; }
  int out(int);
};

@logged int S::out(int x) { return v + x; }

// @mark_a runs first (written first), so its tokens end up inside
// mark_b's: b's statement runs first.
@mark_a @mark_b void both() { order[order_n++] = 'f'; }

int main() {
  if (add(2, 3) != 5 || log_count != 1) __builtin_abort();
  S s;
  if (s.get() != 3 || log_count != 2) __builtin_abort();
  if (S::twice(4) != 8 || log_count != 3) __builtin_abort();
  if (!(s == s) || log_count != 4) __builtin_abort();
  if (s.out(1) != 4 || log_count != 5) __builtin_abort();
  both();
  if (order_n != 3 || order[0] != 'b' || order[1] != 'a' || order[2] != 'f')
    __builtin_abort();
}
