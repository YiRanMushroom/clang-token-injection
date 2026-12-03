// Converted from gcc/testsuite/g++.dg/token-injection/template-lazy-bodies.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection %s -o %t
// RUN: %t
// M6 — member functions injected into a class template specialization: bodies parsed on first need (call, address, constant evaluation, deduced return type, vtable); W<int> is fine although sort() would not compile for it

#include <meta>
#include <algorithm>
#include <vector>

namespace ns {
constexpr int helper(int x) { return x + 1; }
template<class T> struct W {
  T v;
  consteval {
    queue_injection(^^{
      void sort() { std::sort(v.begin(), v.end()); }
      static constexpr int cx() { return helper(sizeof(T)); }
      auto au() const { return v; }
      virtual int vf() { return helper(1); }
      W() : v() {}
      W(T t) : v(t) {}
      ~W() {}
      static int st(T t = T()) { return helper(0); }
    });
  }
};
}
ns::W<int> w;
static_assert(ns::W<char>::cx() == 2);
int main() {
  ns::W<std::vector<int>> wv({3, 1, 2});
  wv.sort();
  if (wv.v[0] != 1) __builtin_abort();
  auto x = w.au();
  int (*p)(int) = &ns::W<int>::st;
  ns::W<int>* pw = &w;
  if (x != 0 || p(1) != 1 || pw->vf() != 2) __builtin_abort();
}
