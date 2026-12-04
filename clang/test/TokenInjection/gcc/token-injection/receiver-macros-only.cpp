// Converted from gcc/testsuite/g++.dg/token-injection/receiver-macros-only.C by dg2lit.py
// XFAIL: *
// clang: needs expression macros consteval name!(params) = impl; (T2-OPER);
// clang: the raw-token parts are covered by TokenInjection/macros/receiver*.cpp.
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -fproc-macro %s -o %t
// RUN: %t
// obj.name!(...): `!` only matches macros (user decision 2026-12-02).
// Round 3: the expression macros are declared as consteval name!(params) = impl;
// (a receiver macro with this before its first parameter); the annotation
// form was removed on 2026-12-04 (macro-expr-annotation-neg.C).
// (1) The macros among the members of the object's class named `name`:
//     expression macros declared by the class (friends), and static consteval member
//     functions with the raw-token macro shape.  Members that are not
//     macros are ignored as if absent.
// (2) Otherwise the enclosing scopes: a raw-token macro found by name, or
//     annotated free functions called as name(obj, args...).
// With a type-dependent receiver all of this happens at instantiation, in
// statement position as well.

#include <meta>
#include <vector>

using seq = std::meta::token_sequence;

// Raw-token macros at namespace scope.
consteval seq size(seq receiver, seq) { return ^^{ (\(receiver).size() * 100) }; }
consteval seq debug(seq, seq) { return ^^{ 1 }; }
consteval seq count(seq receiver, seq) { return ^^{ (\(receiver).v) }; }
consteval seq set(seq receiver, seq args) { return ^^{ \(receiver).v = \(args) * 10; }; }

// An annotated member wins over the raw-token macro at namespace scope;
// an ordinary member function does not.
struct Ann {
  static consteval seq debug_impl(seq, seq) { return ^^{ 2 }; }
  consteval debug!(this Ann&) = debug_impl;
  int size() const { return 7; }
};

// Ordinary members named like a macro are ignored.
struct Plain {
  int v;
  int debug() const { return 9; }
  int count;
};

namespace Raw_macros { consteval seq m(seq receiver, seq args) { return ^^{ (\(receiver).v + \(args)) }; } } namespace Raw_macros { consteval seq n(seq receiver, seq) { return ^^{ \(std::meta::reflect_constant(receiver.size())) }; } } namespace Raw_macros { consteval seq scaled(seq receiver, seq args, int k = 3) {     return ^^{ (\(receiver).v * \(args) * \(std::meta::reflect_constant(k))) };   } } namespace Raw_macros { consteval seq set(seq receiver, seq args) { return ^^{ \(receiver).v = \(args); }; } } // Raw-token member macros get the object's tokens as the receiver.
struct Raw {
  int v;
  friend consteval seq Raw_macros::m(seq receiver, seq args);
  friend consteval seq Raw_macros::n(seq receiver, seq);
  friend consteval seq Raw_macros::scaled(seq receiver, seq args, int k);


  friend consteval seq Raw_macros::set(seq receiver, seq args);
};
struct Derived : Raw { };

// Overload resolution sees the annotated members only.
struct Mixed {
  static consteval seq one_impl(seq, seq) { return ^^{ 1 }; }
  consteval pick!(this Mixed&, int) = one_impl;
  int pick(double) const { return 2; }
};

struct Other { int v; };

// Type-dependent receivers: decided at instantiation.
template <class T> int dbg(T t) { return t.debug!(); }
template <class T> int sz(const T& c) { return c.size!(); }
template <class T> int add(T t) { return t.m!(t.v + 1); }
template <class T> int assign(T t) { t.set!(8); return t.v; }
template <class T> int both(T t) { int k = 2; t.set!((k + 1)); return t.count!() + k; }

// Deferred calls in a lambda (the arguments are parsed at instantiation,
// captures included), in a class template, in a loop (`break` in the
// expansion of a deferred statement macro), with a namespace qualifier.
consteval seq plus(seq receiver, seq args) { return ^^{ ((\(receiver)).v + (\(args))) }; }
consteval seq stop_if(seq receiver, seq args) { return ^^{ if ((\(receiver)).v == \(args)) break; }; }
namespace my { consteval seq twice(seq receiver, seq) { return ^^{ ((\(receiver)).v * 2) }; } }
template <class T> constexpr int cap(T t) { int x = 5; auto l = [=] { return t.plus!(x); }; return l(); }
static_assert(cap(Other{1}) == 6);
constexpr auto gl = [](auto t, int x) { return t.plus!(x); };
static_assert(gl(Other{1}, 2) == 3);
template <class T> struct H {
  T held;
  constexpr int f(int k) const { return held.plus!(k) + this->held.plus!(1); }
};
static_assert(H<Other>{{2}}.f(3) == 8);
template <class T> constexpr int brk(T t) {
  int n = 0;
  for (;; ++n) { t.stop_if!(n); if (n > 10) break; }
  return n;
}
static_assert(brk(Other{3}) == 3);
template <class T> constexpr int q(T t) { return t.my::twice!(); }
static_assert(q(Other{4}) == 8);

// A `case` label from a deferred statement macro; a class qualifier.
consteval seq kase(seq receiver, seq args) { return ^^{ case \(args): return (\(receiver)).v; }; }
template <class T> constexpr int sw(T t, int k) { switch (k) { t.kase!(1); default: return 0; } }
static_assert(sw(Other{7}, 1) == 7 and sw(Other{7}, 2) == 0);
template <class T> constexpr int cq(T t) { return t.Raw::m!(1) + t.template m!(1); }
static_assert(cq(Derived{}) == 2);

int main() {
  std::vector<int> v{1, 2, 3};
  if (v.size!() != 300) __builtin_abort();

  Ann a;
  if (a.debug!() != 2) __builtin_abort();
  if (a.size!() != 700) __builtin_abort();

  Plain p{4, 0};
  if (p.debug!() != 1) __builtin_abort();
  if (p.count!() != 4) __builtin_abort();

  Raw r{3};
  if (r.m!(4) != 7) __builtin_abort();
  if (r.scaled!(2) != 18) __builtin_abort();
  static_assert(Raw_macros::n!() == 0);
  if (r.n!() != 1) __builtin_abort();
  r.set!(5);
  if (r.v != 5) __builtin_abort();
  Derived d{};
  d.set!(6);
  if (d.m!(1) != 7 or d.Raw::m!(2) != 8) __builtin_abort();
  Other o{0};
  o.set!(5);
  if (o.v != 50) __builtin_abort();

  Mixed mx;
  if (mx.pick!(1.5) != 1) __builtin_abort();

  if (dbg(Ann{}) != 2 or dbg(Plain{4, 0}) != 1) __builtin_abort();
  if (sz(v) != 300) __builtin_abort();
  if (add(Raw{3}) != 7) __builtin_abort();
  if (assign(Raw{0}) != 8 or assign(Other{0}) != 80) __builtin_abort();
  if (both(Other{0}) != 32) __builtin_abort();
}
