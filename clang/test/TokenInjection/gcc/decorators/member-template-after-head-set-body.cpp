// Converted from gcc/testsuite/g++.dg/decorators/member-template-after-head-set-body.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass %s -o %t
// RUN: %t | FileCheck %s
// Decorators after the template-head of a member function template of a
// class template (as of a plain class): one that annotates runs per used
// specialization, one that replaces the body (set_body, open-entity) gives
// each specialization its own body

#include <meta>
#include <cstdio>

using namespace std::meta;

struct mark {
  int n;
  consteval decorator_result operator()(info f) const { annotate(f, reflect_constant(n)); return keep(); }
};
// The new body sees the parameters of the specialization; U is bound.
consteval decorator_result twice(info f) {
  set_body(f, ^^{ { return 2 * U(u); } });
  return keep();
}

template <class T> struct M {
  T base;
  template <class U> @mark{ 4 } int h(U u) const { return base + u; }
  template <class U> @twice int g(U u) const { return u; }
};
struct P {
  template <class U> @mark{ 5 } int h(U u) const { return u; }
  template <class U> @twice int g(U u) const { return u; }
};

int main() {
  M<int> m{ 1 };
  P p;
  int a = m.h(2), b = p.h(3), c = m.g(4), d = p.g(5);
  constexpr auto am = annotations_of_with_type(^^M<int>::h<int>, ^^int).size();
  constexpr auto ap = annotations_of_with_type(^^P::h<int>, ^^int).size();
  std::printf("%d %d %d %d %zu %zu\n", a, b, c, d, am, ap);
  if (a != 3 || b != 3 || c != 8 || d != 10 || am != 1 || ap != 1)
    __builtin_abort();
}
// dg2lit: dg-output, see the CHECK lines at the end

// dg-output of the original test:
// CHECK: 3 3 8 10 1 1
