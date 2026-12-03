// Converted from gcc/testsuite/g++.dg/token-injection/macro-expr-operator-fold.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -fproc-macro %s -o %t
// RUN: %t
// Operator macros in fold expressions (user decision 2026-12-02).  A fold is
// nested binary operations with implicit parentheses; when the fold is
// expanded at the instantiation, each step that selects an operator macro
// calls its implementation with receiver = the left operand and args = the
// right operand (pre-parsed elements: an element of the pack, the init
// operand or the result of the inner step), and the expansion replaces the
// step as one expression.  Steps whose operator is not a macro stay
// ordinary.

#include <meta>

using seq = std::meta::token_sequence;

struct V { int v; };

// a + b  ->  V{ (a).v + (b).v }
consteval seq add_impl(seq r, seq a) { return ^^{ V{ (\(r)).v + (\(a)).v } }; }
[[=std::meta::macro_expr(^^add_impl)]] decltype(auto) operator+(V, V) = default;

// a - b  ->  V{ (a).v * 10 + (b).v }: shows the grouping.
consteval seq sub_impl(seq r, seq a) { return ^^{ V{ (\(r)).v * 10 + (\(a)).v } }; }
[[=std::meta::macro_expr(^^sub_impl)]] decltype(auto) operator-(V, V) = default;

// An ordinary operator for another type.
struct W { int v; };
constexpr W operator+(W a, W b) { return W{ a.v + b.v }; }
// Mixed: W + V by a macro, the rest ordinary.
consteval seq wv_impl(seq r, seq a) { return ^^{ W{ (\(r)).v + 1000 * (\(a)).v } }; }
[[=std::meta::macro_expr(^^wv_impl)]] decltype(auto) operator+(W, V) = default;

// a += b as a macro: V& with the sum stored.  Each operand is used once (an
// operand that is the result of the inner step is evaluated where it is
// used, like pasted text).
consteval seq addeq_impl(seq r, seq a) {
  return ^^{ [](V& x, V y) -> V& { x.v += y.v; return x; }(\(r), \(a)) };
}
[[=std::meta::macro_expr(^^addeq_impl)]] decltype(auto) operator+=(V&, V) = default;

template <class... Ts> V right_fold(Ts... ts) { return (ts + ...); }
template <class... Ts> V left_fold(Ts... ts) { return (... + ts); }
template <class... Ts> V binary_fold(Ts... ts) { return (ts + ... + V{100}); }
template <class... Ts> V left_binary(Ts... ts) { return (V{100} + ... + ts); }
template <class... Ts> V right_sub(Ts... ts) { return (ts - ...); }
template <class... Ts> V left_sub(Ts... ts) { return (... - ts); }
template <class... Ts> W mixed(Ts... ts) { return (W{5} + ... + ts); }
template <class... Ts> V assign(V acc, Ts... ts) { (acc += ... += ts); return acc; }
template <class... Ts> V one(Ts... ts) { return (ts + ...); }

// In the part of a block that waits for the instantiation.
consteval seq same(seq r, seq) { return ^^{ (\(r)) }; }
template <class T, class... Ts> V region(T t, Ts... ts) {
  auto u = t.same!();
  return (u + ... + ts);
}

int main() {
  if ((V{1} + V{2}).v != 3) __builtin_abort();
  if (right_fold(V{1}, V{2}, V{3}).v != 6) __builtin_abort();
  if (left_fold(V{1}, V{2}, V{3}).v != 6) __builtin_abort();
  if (binary_fold(V{1}, V{2}).v != 103) __builtin_abort();
  if (left_binary(V{1}, V{2}).v != 103) __builtin_abort();
  // 1 - (2 - 3) = 1*10 + (2*10 + 3) = 33; (1 - 2) - 3 = (12)*10 + 3 = 123
  if (right_sub(V{1}, V{2}, V{3}).v != 33) __builtin_abort();
  if (left_sub(V{1}, V{2}, V{3}).v != 123) __builtin_abort();
  // ((W{5} + W{1}) + V{2}) + W{3}: ordinary, macro, ordinary.
  if (mixed(W{1}, V{2}, W{3}).v != 2009) __builtin_abort();
  if (assign(V{1}, V{2}, V{3}).v != 6) __builtin_abort();
  if (one(V{7}).v != 7) __builtin_abort();
  if (region(V{1}, V{2}, V{3}).v != 6) __builtin_abort();
}
