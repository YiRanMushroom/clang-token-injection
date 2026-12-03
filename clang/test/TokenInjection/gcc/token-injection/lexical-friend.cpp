// Converted from gcc/testsuite/g++.dg/token-injection/lexical-friend.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fproc-macro -Xclang -fmacro-lookup=lexical -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// PROJECT DESIGN (user decision 2026-12-02): with -fmacro-lookup=lexical
// the receiver form expr.name!(...) finds only the macros that ordinary
// unqualified lookup finds at the call (inner scopes hide outer ones), or
// expr.ns::name!(...).  The friend macros of the class of the object are
// not looked at.

#include <meta>

using seq = std::meta::token_sequence;

namespace lib {
  consteval seq twice(seq r, seq) { return ^^{ ((\(r)).v * 2) }; }
  consteval seq only(seq r, seq) { return ^^{ ((\(r)).v) }; }
  struct V {
    int v;
    friend consteval seq twice(seq, seq);
    friend consteval seq only(seq, seq);
  };
}

// A namespace-scope macro of the same name as the friend.
consteval seq twice(seq r, seq) { return ^^{ -1 }; }

constexpr lib::V x{3};
static_assert(x.twice!() == -1);		// not the friend
static_assert(x.twice! == -1);
static_assert(x.lib::twice!() == 6);		// qualified
static_assert(x.lib::only!() == 3);

namespace inner {
  consteval seq twice(seq r, seq) { return ^^{ -2 }; }
  static_assert(x.twice!() == -2);		// the inner scope hides the outer
  constexpr int f() {
    using lib::twice;
    return x.twice!();
  }
  static_assert(f() == 6);
}

// Templates: the same macro whatever the type.
template <class T> constexpr int g(T t) { return t.twice!(); }
static_assert(g(x) == -1);

int h() { return x.only!(); } // expected-error {{macro 'only' has not been declared}}
