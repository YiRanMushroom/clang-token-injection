// Converted from gcc/testsuite/g++.dg/token-injection/integration-receiver-injected.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -fproc-macro %s -o %t
// RUN: %t
// Integration: obj.name!() written in a template and in tokens a consteval block injects into it, in expression and
// statement position (KNOWN_ISSUES 177). Spec 3.7 (387f79e): with only size!(this auto&&, ...) visible where the
// template is defined, the written call is expanded there; the injected tokens are read at each instantiation, where
// the friend of Own is found through the receiver.

#include <meta>

using seq = std::meta::token_sequence;

// A raw-token macro with the name of an ordinary member function.
consteval auto size(seq receiver, seq) -> seq { return ^^{ ((\(receiver)).size() * 10) }; }
consteval size!(this auto&&, ...) = size;
struct Two { constexpr int size() const { return 2; } };

// A class with a friend macro of that name: it wins where it is found.
consteval auto own_impl(seq, seq) -> seq { return ^^{ 7 }; }
struct Own {
  constexpr int size() const { return 3; }
  friend consteval size!(this const Own&) = own_impl;
};

template <class T> struct Box {
  T held;
  constexpr int written() const { return held.size!(); }
  consteval {
    std::meta::queue_injection(^^{
      constexpr int injected() const { return held.size!(); }
    });
  }
};
static_assert(Box<Two>{}.written() == 20 && Box<Two>{}.injected() == 20);
static_assert(Box<Own>{}.written() == 30 && Box<Own>{}.injected() == 7);
constexpr Own own{};
static_assert(own.size!() == 7);

// Statement position, in a loop.
consteval auto bump(seq r, seq) -> seq { return ^^{ ++(\(r)).n; }; } consteval bump!(this auto&&, ...) = bump;
struct C { int n = 0; };
template <class T> int f(T t)
{
  for (int i = 0; i < 3; ++i)
    {
      t.bump!();
      consteval { std::meta::queue_injection(^^{ t.bump!(); if (i == 1) continue; }); }
      t.n += 100;
    }
  return t.n;
}

int main()
{
  if (f(C{}) != 206) __builtin_abort();
}
