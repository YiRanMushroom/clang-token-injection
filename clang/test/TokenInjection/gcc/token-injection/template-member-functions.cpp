// Converted from gcc/testsuite/g++.dg/token-injection/template-member-functions.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support %s -o %t
// RUN: %t
// P4380R1 §2.1 — member function definitions, nested classes and member templates injected into a class template
// §2.1 injects a nested struct, a static variable template, a member template
// and a constructor template into `DynRef<Iface>`.  A run test, so that
// missing definitions are caught at link time.

#include <meta>
#include <string_view>

consteval std::meta::token_sequence make_getter(std::string_view name, std::meta::info type) {
  return ^^{
    auto \(std::meta::id("get_", name))() const -> \(type) const& {
      return \(std::meta::id("m_", name));
    }
  };
}

template <class T>
struct Box {
  T m_v;
  consteval {
    queue_injection(make_getter("v", ^^T));
    queue_injection(^^{ struct Node { \(^^T) value; Node* next; }; });
    queue_injection(^^{ static int count() { return \(std::meta::reflect_constant(static_cast<int>(sizeof(T)))); } });
    queue_injection(^^{ template <class U> auto plus(U u) const { return m_v + u; } });
    queue_injection(^^{ template <class U> static constexpr int pair_size = sizeof(U) + \(std::meta::reflect_constant(static_cast<int>(sizeof(T)))); });
  }
};

int main() {
  Box<int> bi{3};
  Box<double> bd{1.5};
  if (bi.get_v() != 3 || bd.get_v() != 1.5) __builtin_abort();
  if (Box<int>::count() != sizeof(int)) __builtin_abort();
  if (Box<char>::count() != 1) __builtin_abort();
  Box<int>::Node n{7, nullptr};
  if (n.value != 7) __builtin_abort();
  if (bi.plus(0.5) != 3.5) __builtin_abort();
  if (Box<char>::pair_size<char> != 2) __builtin_abort();
}
