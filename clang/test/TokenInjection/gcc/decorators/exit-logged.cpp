// Converted from gcc/testsuite/g++.dg/decorators/exit-logged.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass -Xclang -ftoken-reflections %s -o %t
// RUN: %t
// X2 decorators exit — a decorator on a function runs on the real function after its declarator, before its body is parsed: it sees the parameters (the wrapping @logged is in exit-logged-needs-set_body.C)

#include <meta>

using namespace std::meta;

consteval decorator_result count_params(info f) {
  return define_outside(^^{
    constexpr int \(id(identifier_of(f), "_arity")) = \(std::meta::reflect_constant(parameters_of(f).size()));
  });
}

// A declaration without a body; the definition comes later.
@count_params int later(int, char, long);
static_assert(later_arity == 3);
int later(int a, char b, long c) { return a + b + c; }

// A definition: the decorator runs before the body is parsed; the
// constant is defined after the function.
@count_params int compute(int x, int y) { return x * y + 1; }
static_assert(compute_arity == 2);

// The decorator applies only to the declaration it precedes: this overload
// is an ordinary function.
int compute(double) { return -1; }

int main() {
  if (compute(6, 7) != 43 or compute(2.0) != -1) __builtin_abort();
  if (later(1, 2, 3) != 6) __builtin_abort();
}
