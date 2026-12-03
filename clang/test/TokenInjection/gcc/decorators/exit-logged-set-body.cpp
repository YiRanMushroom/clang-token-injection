// Converted from gcc/testsuite/g++.dg/decorators/exit-logged-set-body.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass -Xclang -ftoken-reflections %s -o %t
// RUN: %t | FileCheck %s
// X2 decorators exit (ported to set_body, open-entity) — @logged on a
// function: the decorator wraps the written body (body_tokens_of, read
// before the body is parsed) so that each call is logged

#include <meta>
#include <cstdio>

using namespace std::meta;

consteval decorator_result logged(info f) {
  auto old = body_tokens_of(function_body_of(f));
  set_body(f, ^^{ {
    std::printf("call %s\n", \(str_lit(identifier_of(f))));
    \tokens(old)
  } });
  return keep();
}

int calls = 0;

@logged int compute(int x, int y) {
  ++calls;
  return x * y + 1;
}

// The decorator applies only to the declaration it precedes: this overload
// is an ordinary function.
int compute(double) { return -1; }

int main() {
  if (compute(6, 7) != 43 or calls != 1) __builtin_abort();
  if (compute(2.0) != -1 or calls != 1) __builtin_abort();
}
// dg2lit: dg-output, see the CHECK lines at the end

// dg-output of the original test:
// CHECK: call compute
