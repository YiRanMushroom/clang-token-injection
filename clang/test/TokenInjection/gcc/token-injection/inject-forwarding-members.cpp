// Converted from gcc/testsuite/g++.dg/token-injection/inject-forwarding-members.C by dg2lit.py
// XFAIL: *
// clang: needs entity tokens that designate their entity where injected tokens are parsed (T1-ENTITY).
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection %s -o %t
// RUN: %t
// P4380R1 §2.1 — build parameter and argument lists piecewise with list_builder, optional `const` token (example from P3294R2 §4.11)
// Uses std::meta::list_builder and std::meta::id from M2.

#include <meta>
#include <string_view>
#include <type_traits>

consteval auto tokens_for(std::meta::info mem) -> std::meta::token_sequence {
  std::meta::list_builder params(^^{ , }), args(^^{ , });
  int k = 0;
  for (auto param : parameters_of(mem)) {
    auto pN = std::meta::id("p", k++);
    params += ^^{ \(type_of(param)) \(pN) };
    args += ^^{ \(pN) };
  }

  // the trailing const for the member function: one token or none
  auto quals = is_const(type_of(mem)) ? ^^{ const } : ^^{ };

  auto name = std::meta::id(identifier_of(mem));
  return ^^{
    auto \(name)(\(params)) \(quals) -> \(return_type_of(mem))
    {
      return impl.\(name)(\(args));
    }
  };
}

struct Impl {
  int f(char x, double y) { return x + static_cast<int>(y); }
  void g(int* q) const { *q = 7; }
};

struct Wrapper {
  Impl impl;
  consteval {
    for (auto mem : members_of(^^Impl, std::meta::access_context::unchecked())) {
      if (is_function(mem) && !is_special_member_function(mem) && has_identifier(mem))
        queue_injection(tokens_for(mem));
    }
  }
};

static_assert(std::is_same_v<decltype(&Wrapper::f), int (Wrapper::*)(char, double)>);
static_assert(std::is_same_v<decltype(&Wrapper::g), void (Wrapper::*)(int*) const>);

int main() {
  Wrapper w;
  if (w.f(1, 2.0) != 3) __builtin_abort();
  int v = 0;
  const Wrapper cw{};
  cw.g(&v);
  if (v != 7) __builtin_abort();
}
