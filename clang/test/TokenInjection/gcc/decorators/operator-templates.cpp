// Converted from gcc/testsuite/g++.dg/decorators/operator-templates.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass %s -o %t
// RUN: %t
// Decorated operator function templates (ported to set_body, open-entity):
// an operator expression runs the decorators on the selected
// specialization like a call, and the body they give it is used, also in
// constant expressions; member operator() and operator[] templates.  (The
// discard and re-resolution rule of the transformed forms needs a
// signature change: operator-templates-needs-remove.C.)

#include <meta>

using namespace std::meta;

template <class T> struct W { T v; };

consteval decorator_result plus1000(info f) {
  set_body(f, ^^{ { return a.v + b.v + 1000; } });
  return keep();
}
template <class T> @plus1000 constexpr T operator+(W<T> a, W<T> b) { return a.v + b.v; }

constexpr W<int> x{1}, y{2};
static_assert(operator+(x, y) == 1003);
static_assert(x + y == 1003);

template <class T> constexpr int sum(T a, T b) { return a + b; }
static_assert(sum(x, y) == 1003);

consteval decorator_result call1000(info f) {
  set_body(f, ^^{ { return a + 1000; } });
  return keep();
}
consteval decorator_result sub1000(info f) {
  set_body(f, ^^{ { return a + 2000; } });
  return keep();
}
consteval decorator_result mplus(info f) {
  set_body(f, ^^{ { return a + 3000; } });
  return keep();
}
struct F {
  template <class T> @call1000 constexpr int operator()(T a) const { return a; }
  template <class T> @sub1000 constexpr int operator[](T a) const { return a; }
  template <class T> @mplus constexpr int operator+(T a) const { return a; }
};
constexpr F f{};
static_assert(f(1) == 1001);
static_assert(f.operator()(1) == 1001);
static_assert(f[1] == 2001);
static_assert(f.operator[](1) == 2001);
static_assert(f + 1 == 3001);

int main() {
  if (x + y != 1003 || f(2) != 1002 || f[2] != 2002 || f + 2 != 3002)
    __builtin_abort ();
}
