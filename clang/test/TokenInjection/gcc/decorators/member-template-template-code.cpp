// Converted from gcc/testsuite/g++.dg/decorators/member-template-template-code.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass %s -o %t
// RUN: %t
// Decorated member function templates and static data member templates
// (decorators after the template-head, also in a class template): the
// decorators run on each used specialization; the member template itself
// is unchanged (if constexpr, packs, the levels of an enclosing class
// template behave as in any template).
#include <meta>
consteval std::meta::decorator_result same(std::meta::info p) {
  if (not has_template_arguments(p)) throw "not a specialization";
  return std::meta::keep();
}
struct A { int v = 4; };
struct B { int v = 1; int w = 7; };
struct C {
  int base = 100;
  template <class T> @same int f(T t) const { if constexpr (requires { t.w; }) return t.w + base; else return t.v; }
  template <class... Ts> @same int g(Ts... ts) const { return (0 + ... + ts); }
  template <class T> @same static constexpr T sv = T(3);
};
template <class U> struct CT {
  U u;
  template <class T> @same int f(T t) const { if constexpr (requires { t.w; }) return t.w + u; else return t.v; }
};
int main() {
  C c;
  if (c.f(A{}) != 4 || c.f(B{}) != 107 || c.g(1, 2, 3) != 6 || c.g() != 0)
    __builtin_abort ();
  if (CT<int>{5}.f(B{}) != 12 || CT<int>{5}.f(A{}) != 4 || C::sv<int> != 3)
    __builtin_abort ();
}
