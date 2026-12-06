// Converted from gcc/testsuite/g++.dg/token-injection/defer-block-1.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -fproc-macro -Wreturn-type %s -o %t
// RUN: %t
// Rest-of-block deferral (user decision 2026-12-02): in a template, a
// macro call whose selection depends on a template parameter defers that
// statement and the rest of the innermost enclosing block to the
// instantiation, where the tokens go through the normal parser (splicing).
#include <meta>
using seq = std::meta::token_sequence;

struct S { int v; using type = long; };
consteval seq plus(seq r, seq) { return ^^{ \(r).v + }; } consteval plus!(this auto&&, ...) = plus;
consteval seq ty(seq r, seq) { return ^^{ decltype(\(r).v) }; } consteval ty!(this auto&&, ...) = ty;
consteval seq decl(seq r, seq a) { return ^^{ int \(a) = \(r).v; }; } consteval decl!(this auto&&, ...) = decl;
consteval seq ret(seq r, seq) { return ^^{ return \(r).v; }; } consteval ret!(this auto&&, ...) = ret;
consteval seq brk(seq r, seq a) { return ^^{ if (\(r).v == \(a)) break; }; } consteval brk!(this auto&&, ...) = brk;
consteval seq set(seq r, seq a) { return ^^{ \(r).v = \(a); }; } consteval set!(this auto&&, ...) = set;

// A declaration made by the expansion is visible in the rest of the block.
template <class T> constexpr int f1(T t) { t.decl!(k); return k; }
static_assert(f1(S{3}) == 3);

// The only return statement is in the expansion: constexpr and auto.
template <class T> constexpr int f2(T t) { t.ret!(); }
static_assert(f2(S{4}) == 4);
template <class T> auto f7(T t) { t.ret!(); }
int x7 = f7(S{1});

// Partial expansions; locals declared before the call are visible.
template <class T> constexpr int f3(T t) { int a = 1; return a + t.plus!() 1; }
static_assert(f3(S{4}) == 6);

// In the deferred region `typename` is allowed but not required.
template <class T> constexpr int f4(T t) {
  t.ty!() x = 3;
  typename T::type y = 2;
  T::type z = 1;
  typename S::type w = 0;
  return x + y + z + w;
}
static_assert(f4(S{4}) == 6);

// Nested block: the rest of the innermost block only; loop context kept.
template <class T> constexpr int f5(T t) {
  int n = 0;
  for (;; ++n) { int before = n; t.brk!(before); }
  return n;
}
static_assert(f5(S{3}) == 3);
template <class T> constexpr int f6(T t) {
  int r = 0;
  { t.set!(5); r = t.v; }
  if (r) { r += 1; }
  return r;
}
static_assert(f6(S{3}) == 6);

// Expression position inside a larger statement: from that statement on.
template <class T> int f8(T t) { if (t.v) return t.plus!() 1; return 0; }
int x8 = f8(S{1});

// Lambda body; member function of a class template.
template <class T> constexpr int f9(T t) { auto l = [=] { t.decl!(q); return q + 1; }; return l(); }
static_assert(f9(S{3}) == 4);
template <class T> struct H {
  T held;
  constexpr int g() const { held.decl!(k); return this->held.plus!() k; }
};
static_assert(H<S>{{2}}.g() == 4);

// Each instantiation parses the region again.
struct D { double v; };
template <class T> constexpr auto f10(T t) { t.ty!() x = t.v; return x / 2; }
static_assert(f10(S{3}) == 1 and f10(D{3}) == 1.5);

int main() { return x7 + x8 - 3; }
