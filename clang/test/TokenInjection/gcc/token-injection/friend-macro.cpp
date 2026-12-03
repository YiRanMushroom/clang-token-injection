// Converted from gcc/testsuite/g++.dg/token-injection/friend-macro.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fproc-macro -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// PROJECT DESIGN (milestones-r1.md, user decisions 2026-12-02): macros are
// declared at namespace scope.  A class associates a macro with itself by a
// friend declaration: a raw-token macro that is defined before the class is
// declared friend; an expression macro is a hidden friend, `= default`.
// The receiver form `obj.name!(...)` looks at the friend macros of the
// class of the object and of its bases first.

#include <meta>

using seq = std::meta::token_sequence;

consteval auto twice(seq r, seq) -> seq { return ^^{ ((\(r)).v * 2) }; }
consteval auto get_impl(seq r, seq a) -> seq { return ^^{ ((\(r)).v + (\(a))) }; }
consteval auto add_impl(seq, seq) -> seq { return ^^{ 100 }; }
consteval auto idx_impl(seq, seq) -> seq { return ^^{ 7 }; }
consteval auto asg_impl(seq, seq) -> seq { return ^^{ 9 }; }

consteval auto k5(seq, seq) -> seq { return ^^{ 5 }; }

// A namespace-scope macro of the same name: the friend comes first.
namespace other {
  consteval auto twice(seq, seq) -> seq { return ^^{ -1 }; }
}

struct V {
  int v;
  friend consteval auto twice(seq, seq) -> seq;
  [[=std::meta::macro_expr(^^get_impl)]] friend decltype(auto) get(const V&, int) = default;
  [[=std::meta::macro_expr(^^add_impl)]] friend decltype(auto) operator+(V, V) = default;
  // With the annotation, operator[] and operator= may be non-members.
  [[=std::meta::macro_expr(^^idx_impl)]] friend decltype(auto) operator[](const V&, int) = default;
  [[=std::meta::macro_expr(^^asg_impl)]] friend decltype(auto) operator=(const V&, const char*) = default;
  // A macro defined before the class is usable anywhere inside it.
  constexpr int in() const { return (*this).twice!(); }
  friend consteval auto k5(seq, seq) -> seq;
  static constexpr int early = k5!();
};
struct D : V { };

[[=std::meta::macro_expr(^^add_impl)]] decltype(auto) ns(int) = default;
template <class T> [[=std::meta::macro_expr(^^add_impl)]] decltype(auto) nst(T) = default;

constexpr V x{3};
static_assert(x.twice!() == 6);
static_assert(D{4}.twice!() == 8);		// friends of a base
static_assert(x.get!(1) == 4);
static_assert(D{4}.get!(1) == 5);
static_assert(ns!(1) == 100 && nst!(1) == 100);
static_assert(x + x == 100);
static_assert(x[0] == 7);
static_assert((x = "a") == 9);
static_assert(x.V::twice!() == 6);		// the friends of V only
static_assert(x.in() == 6 && V::early == 5);

namespace use_other {
  using other::twice;
  static_assert(x.twice!() == 6);		// the friend, not other::twice
  static_assert(x.v.twice!() == -1);		// int has no friends
}

// A local variable does not hide a macro.
constexpr int local() { int twice = 1; V y{5}; return y.twice!() + twice; }
static_assert(local() == 11);

// In a template, with a dependent receiver.
template <class T> constexpr int tw(T t) { return t.twice!() + t.get!(1); }
static_assert(tw(V{2}) == 7 && tw(D{2}) == 7);

// Friends of a class template.
template <class T> struct W {
  T v;
  friend consteval auto twice(seq, seq) -> seq;
  [[=std::meta::macro_expr(^^get_impl)]] friend decltype(auto) get(const W&, int) = default;
  [[=std::meta::macro_expr(^^idx_impl)]] friend decltype(auto) operator[](const W&, int) = default;
};
constexpr W<int> w{5};
static_assert(w.twice!() == 10 && w.get!(2) == 7 && w[1] == 7);
