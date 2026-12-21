// Converted from gcc/testsuite/g++.dg/token-injection/template-property-template.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support %s -o %t
// RUN: %t
// P4380R1 §2.1 — a property helper (member, getter, setter) used from a class template (example from P3294R2 §4.7)

#include <meta>
#include <string_view>

consteval auto property(std::meta::info type, std::string_view name) -> void {
  auto member = std::meta::id("m_", name);

  queue_injection(^^{ \(type) \(member); });

  queue_injection(^^{
    auto \(std::meta::id("get_", name))() -> \(type) const& {
      return \(member);
    }
  });

  queue_injection(^^{
    auto \(std::meta::id("set_", name))(\(type) const& x) -> void {
      \(member) = x;
    }
  });
}

template <class K, class V>
struct Entry {
  consteval {
    property(^^K, "key");
    property(^^V, "value");
  }
};

int main() {
  Entry<int, double> e;
  e.set_key(1);
  e.set_value(2.5);
  if (e.get_key() != 1 || e.get_value() != 2.5) __builtin_abort();

  Entry<char, Entry<int, int>> nested;
  nested.set_key('k');
  nested.m_value.set_value(9);
  if (nested.get_value().m_value != 9) __builtin_abort();
}
