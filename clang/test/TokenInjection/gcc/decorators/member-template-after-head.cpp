// Converted from gcc/testsuite/g++.dg/decorators/member-template-after-head.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass %s -o %t
// RUN: %t | FileCheck %s
// Decorators after the template-head of a member function template of a class template (as of a plain class) run on each used specialization (the version with a decorator that replaces each specialization is member-template-after-head-needs-set_body.C)

#include <meta>
#include <cstdio>

using namespace std::meta;

struct mark {
  int n;
  consteval decorator_result operator()(info f) const { annotate(f, reflect_constant(n)); return keep(); }
};

template <class T> struct M {
  T base;
  template <class U> @mark{ 4 } int h(U u) const { return base + u; }
};
struct P {
  template <class U> @mark{ 5 } int h(U u) const { return u; }
};

int main() {
  M<int> m{ 1 };
  P p;
  int a = m.h(2), b = p.h(3);
  constexpr auto am = annotations_of_with_type(^^M<int>::h<int>, ^^int).size();
  constexpr auto ap = annotations_of_with_type(^^P::h<int>, ^^int).size();
  std::printf("%d %d %zu %zu\n", a, b, am, ap);
  if (a != 3 || b != 3 || am != 1 || ap != 1)
    __builtin_abort();
}
// dg2lit: dg-output, see the CHECK lines at the end

// dg-output of the original test:
// CHECK: 3 3 1 1
