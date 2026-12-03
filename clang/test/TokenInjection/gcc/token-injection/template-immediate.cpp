// Converted from gcc/testsuite/g++.dg/token-injection/template-immediate.C by dg2lit.py
// XFAIL: *
// clang: needs injection during template instantiation (T3-INST).
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection %s -o %t
// RUN: %t
// M6 — immediate_injection and the namespace form of queue_injection from consteval blocks in templates

#include <meta>
namespace N {}
template <class T> struct S {
  T a;
  consteval {
    std::meta::immediate_injection(^^{ T twice() const { return a + a; } static constexpr int k = sizeof(T); });
    // visible at once
    for (auto m : members_of(^^S, std::meta::access_context::unchecked()))
      if (has_identifier(m) && identifier_of(m) == "k")
        std::meta::queue_injection(^^{ static constexpr int k2 = k * 2; });
  }
};
template <class T> T f(T v) {
  consteval { std::meta::immediate_injection(^^{ T w = v * 3; }); }
  consteval { std::meta::immediate_injection(^^{ return w + 1; }); }
}
template <int I> struct NS {
  consteval { queue_injection(^^N, ^^{ constexpr int \(std::meta::id("inst", I)) = \(I); }); }
};
NS<1> n1; NS<7> n7;
template <class T> int g() {
  consteval { queue_injection(^^N, ^^{ constexpr int \(std::meta::id("sz", sizeof(T))) = 1; }); }
  return 0;
}
int gi = g<char>();
static_assert(N::inst1 == 1 && N::inst7 == 7);
int main() {
  S<int> s{4};
  if (s.twice() != 8 || S<char>::k != 1 || S<int>::k2 != 8) __builtin_abort();
  if (f(2) != 7 || f(1.5) != 5.5) __builtin_abort();
}
