// Converted from gcc/testsuite/g++.dg/token-injection/macro-not-a-macro-call.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fproc-macro -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// P4380R1 §3, project form (raw-token macro) — existing uses of `!` followed by a bracket keep their meaning
// PROJECT DESIGN (milestones-r1.md, M4): an invocation needs the NAME of a
// function directly before the `!`; none of the forms below has one, with or
// without -fproc-macro.  (`x !(y)` with `x` a variable is rejected as a callee
// in neg-not-a-macro.C and stays an error as today.)

#include <meta>

struct B {
  bool v;
  constexpr bool operator!() const { return !v; }
};

constexpr bool f(bool x, bool y) {
  bool a = !(x);
  bool b = x && !(y);
  bool c = x &&!(y);
  bool d = x != (y);
  bool e = x ==!(y);
  if (!(x)) return false;
  return !(a) && b && c && d && e;
}
static_assert(f(true, false));

constexpr B b{false};
static_assert(b.operator!());
static_assert(!(b.operator!()) == false);
constexpr bool g(B x) { return !(x); }
static_assert(g(b));

// `!` followed by `[` is a negated lambda today and stays one.
static_assert(![] { return false; }());
constexpr bool h(bool x) { return x &&![] { return false; }(); }
static_assert(h(true));
