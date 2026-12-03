// Converted from gcc/testsuite/g++.dg/decorators/inst-replace-lookup.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass %s -o %t
// RUN: %t
// Replace at instantiation: names in the tokens are looked up as of the
// definition of the class template, with argument-dependent lookup at the
// instantiation; what is declared later is brought in by interpolating its
// reflection.  The template parameters are usable by name.

#include <meta>

using namespace std::meta;

namespace lib {
  int early (int x) { return x + 1; }
}
namespace n { struct A { int k = 2; }; }
struct Later;			// declared before, complete at the instantiation

consteval decorator_result per_arg(info);
consteval decorator_result hooked(info) { return on_instantiation(^^per_arg); }

@hooked template <class T> struct Box { T v; };

namespace lib::detail {
  int helper (int x) { return x * 10; }
  struct Type { int k = 4; };
  constexpr int var = 6;
  template <class U> U twice (U u) { return u + u; }
}
namespace n { int adl (A a) { return a.k * 100; } }
struct Later { int z = 8; };

consteval decorator_result per_arg(info spec) {
  return replace(^^{
    struct Box {
      int a = lib::early (1);
      int f = \(^^lib::detail::helper) (1);
      \(^^lib::detail::Type) t;
      int v = \(^^lib::detail::var);
      int w = \(^^lib::detail::twice) (3);
      int d = adl (T{});
      T orig;
      Later l;
      int g () const { return \(^^lib::detail::helper) (2) + adl (orig); }
    };
  });
}

int main() {
  Box<n::A> b;
  if (b.a != 2 || b.f != 10 || b.t.k != 4 || b.v != 6 || b.w != 6
      || b.d != 200 || b.orig.k != 2 || b.l.z != 8 || b.g () != 220)
    __builtin_abort ();
}
