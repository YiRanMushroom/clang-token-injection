// Converted from gcc/testsuite/g++.dg/token-injection/inject-postfix-increment.C by dg2lit.py
// XFAIL: *
// clang: needs entity tokens that designate their entity where injected tokens are parsed (T1-ENTITY).
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection %s -o %t
// RUN: %t
// P4380R1 §2.4 — postfix increment generated from the existing prefix increment
// This is one line of the §2.4 iterator_interface (exit-iterator-interface.C)
// on its own; the class is passed in explicitly.

#include <meta>
#include <type_traits>
#include <utility>

consteval auto postfix_increment(std::meta::info cls) -> void {
  queue_injection(^^{
    constexpr auto operator++(int) -> \(cls) { auto tmp = *this; ++*this; return tmp; }
  });
}

struct C {
  int i;

  constexpr auto operator++() -> C& {
    ++i;
    return *this;
  }

  consteval { postfix_increment(^^C); }
};

static_assert(std::is_same_v<decltype(std::declval<C&>()++), C>);

int main() {
  C c{1};
  C old = c++;
  if (old.i != 1 || c.i != 2) __builtin_abort();
}
