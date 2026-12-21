// Converted from gcc/testsuite/g++.dg/token-injection/template-basic.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support %s -o %t
// RUN: %t
// M6 — a consteval block in a class template queues tokens: parsed as members of each specialization when it is instantiated

#include <meta>
namespace lib { inline int twice(int x) { return 2 * x; } }
template <class T> struct Box {
  T value;
  consteval {
    std::meta::queue_injection(^^{
      T get() const { return value; }
      void set(T v) { value = v; }
      int tw() const { return lib::twice(sz()); }
      static constexpr int sz() { return sizeof(T); }
    });
  }
};
template <class T> struct Rec {
  T a; T b;
  consteval {
    for (auto m : nonstatic_data_members_of(^^Rec, std::meta::access_context::unchecked()))
      std::meta::queue_injection(^^{
        auto \(std::meta::id("get_", identifier_of(m)))() const { return this->\(m); }
      });
  }
};
int main() {
  Box<int> b; b.set(3);
  Box<double> d; d.set(1.5);
  Rec<long> r{4, 5};
  if (d.get() != 1.5 || b.tw() != 8 || d.tw() != 16 || r.get_a() != 4 || r.get_b() != 5) __builtin_abort();
  return b.get() != 3;
}
