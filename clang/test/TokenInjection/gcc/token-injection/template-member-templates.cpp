// Converted from gcc/testsuite/g++.dg/token-injection/template-member-templates.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection %s -o %t
// RUN: %t
// M6 — member templates, nested classes and nested class templates injected into a class template specialization

#include <meta>
template <class T>
struct Box {
  T m_v;
  consteval {
    queue_injection(^^{ template <class U> auto plus(U u) const { return m_v + u; } });
    queue_injection(^^{ template <class U> static constexpr int pair_size = sizeof(U) + sizeof(T); });
    queue_injection(^^{ struct Node { T value; Node* next; int f() { return sizeof(Box) + sizeof(T); } }; });
    queue_injection(^^{ template <class U> struct In { U u; T t; int g() { return sizeof(U) + sizeof(T); } }; });
  }
};
int main() {
  Box<int> bi{3};
  Box<int>::Node n{7, nullptr};
  Box<int>::In<char> in;
  if (in.g() != 5 || n.f() != 8) __builtin_abort();
  if (Box<char>::pair_size<char> != 2) __builtin_abort();
  if (bi.plus(0.5) != 3.5) __builtin_abort();
}
