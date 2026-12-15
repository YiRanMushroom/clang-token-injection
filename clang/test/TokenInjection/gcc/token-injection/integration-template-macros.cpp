// Converted from gcc/testsuite/g++.dg/token-injection/integration-template-macros.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fproc-macro %s -o %t
// RUN: %t
// Integration (M6 with M4/M7/M8): tokens injected into a template and parsed at instantiation use raw-token macros, receiver macros and expression macros; a dependent expression-macro call next to an injection

#include <meta>

using seq = std::meta::token_sequence;

consteval auto sz(seq receiver, seq) -> seq { return ^^{ (\(receiver)).size() }; } consteval sz!(this auto&&, ...) = sz;
consteval auto twice_m(seq, seq args) -> seq { return ^^{ ((\(args)) * 2) }; } consteval twice_m!(...) = twice_m;

consteval auto id_impl(seq, seq args) -> seq { return args; }
consteval id!(int x) = id_impl;

consteval auto plus_impl(seq receiver, seq args) -> seq
{ return ^^{ ((\(receiver)).v + (\(args))) }; }
struct Num {
  int v;
  friend consteval plus!(this Num&, int) = plus_impl;
};

struct Two { constexpr int size() const { return 2; } };
struct Five { constexpr int size() const { return 5; } };

// Class template: the injected members are parsed per specialization.
template <class T> struct Box {
  T held;
  consteval {
    std::meta::queue_injection(^^{
      constexpr int a() const { return held.sz!(); }
      constexpr int b() const { return twice_m!(held.size()); }
      constexpr int c() const { return id!(held.size() + 1); }
      constexpr int d() const { Num n{held.size()}; return n.plus!(10); }
    });
  }
};

// Function template: statements injected into the instantiated body.
template <class T> int ft(T t)
{
  consteval {
    std::meta::queue_injection(^^{ return t.sz!() + twice_m!(1) + id!(5); });
  }
}

// A dependent expression-macro call (M8 late expansion) in a template that
// also injects at instantiation.
template <class T> struct Mix {
  T t;
  constexpr int w() const { return id!(t); }
  consteval {
    std::meta::queue_injection(^^{ constexpr int x() const { return id!(t) + w(); } });
  }
};

int main()
{
  Box<Two> b2{};
  Box<Five> b5{};
  if (b2.a() != 2 || b5.a() != 5) __builtin_abort();
  if (b2.b() != 4 || b5.b() != 10) __builtin_abort();
  if (b2.c() != 3 || b5.c() != 6) __builtin_abort();
  if (b2.d() != 12 || b5.d() != 15) __builtin_abort();
  if (ft(Two{}) != 9 || ft(Five{}) != 12) __builtin_abort();
  Mix<int> m{7};
  if (m.w() != 7 || m.x() != 14) __builtin_abort();
}
