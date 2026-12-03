// Converted from gcc/testsuite/g++.dg/token-injection/inject-getter.C by dg2lit.py
// XFAIL: *
// clang: needs entity tokens that designate their entity where injected tokens are parsed (T1-ENTITY).
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection %s -o %t
// RUN: %t
// P4380R1 §2 — the make_getter example: queue a member function into a class body (old plan §3.1 example, new spelling)

#include <meta>
#include <string_view>
#include <type_traits>

consteval auto make_getter(std::string_view name, std::meta::info type)
    -> std::meta::token_sequence {
  return ^^{
    auto \(std::meta::id("get_", name))() const -> \(type) const& {
      return \(std::meta::id("m_", name));
    }
  };
}

struct S {
  int m_x;
  consteval { queue_injection(make_getter("x", ^^int)); }
};

static_assert(std::is_same_v<decltype(&S::get_x), int const& (S::*)() const>);

int main() {
  S s{42};
  if (s.get_x() != 42) __builtin_abort();
  if (&s.get_x() != &s.m_x) __builtin_abort();
}
