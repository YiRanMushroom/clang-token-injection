// Converted from gcc/testsuite/g++.dg/token-injection/integration-receiver-injected.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -fproc-macro %s -o %t
// RUN: %t
// Integration (M6 with the macros-only rule and deferral of 2026-12-02): obj.name!() in tokens injected into a template means the same as the call written in the template, in expression and statement position (KNOWN_ISSUES 177)

#include <meta>

using seq = std::meta::token_sequence;

// A raw-token macro with the name of an ordinary member function.
consteval auto size(seq receiver, seq) -> seq { return ^^{ ((\(receiver)).size() * 10) }; }
consteval size!(this auto&&, ...) = size;
struct Two { constexpr int size() const { return 2; } };

// A class with an annotated member macro of that name: it wins.
consteval auto own_impl(seq, seq) -> seq { return ^^{ 7 }; }
struct Own { friend consteval size!(this const Own&) = own_impl; };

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
static_assert(Box<Own>{}.written() == 7 && Box<Own>{}.injected() == 7);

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
