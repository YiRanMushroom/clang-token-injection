// Converted from gcc/testsuite/g++.dg/token-injection/macro-expr-operator-comma-call.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -fproc-macro %s -o %t
// RUN: %t
// Operator macros for the comma operator and the call operator (user
// decision 2026-12-02).
// - `a, b` in a comma expression selects an annotated operator, like any
//   binary operator: receiver = the left operand, args = the right one, the
//   expansion spliced.  The commas of declarations, argument lists and
//   initializer lists are not operators.  Comma folds expand per step.
// - `f(args)` where `f` is an object: the annotated non-member operator()
//   declarations (object as first parameter, `= default`) are candidates
//   next to the class's member operator(); if a macro is selected, receiver
//   = the callee, args = the arguments, and the expansion replaces the whole
//   call.  An ordinary member that is selected is an ordinary call.

#include <meta>
#include <string_view>

using seq = std::meta::token_sequence;

// ---- comma
struct L { int v; };
consteval seq comma_impl(seq r, seq a) { return ^^{ L{ (\(r)).v * 10 + (\(a)).v } }; }
[[=std::meta::macro_expr(^^comma_impl)]] decltype(auto) operator,(L, L) = default;

constexpr int plain2(L x, L y) { return x.v + y.v; }

int outside() {
  L a{1}, b{2}, c{3};			// declarators, not operators
  int s = plain2(a, b);			// arguments, not operators
  L arr[] = { a, b };			// initializers, not operators
  return (a, b, c).v + 1000 * s + 10000 * arr[1].v;	// ((a, b), c) = 123
}
template <class T> int tcomma(T a, T b) { return (a, b).v; }
template <class... Ts> L right_cfold(Ts... ts) { return (ts, ...); }
template <class... Ts> L left_cfold(Ts... ts) { return (..., ts); }
int ints() { int i = 1, j = 2; return (i, j); }	// not a macro

// ---- call
// In a function template the statement is parsed again as a region, where
// args are the tokens as written (`a...` for tcallp): the impls put them
// where a pack expansion is valid.  A call whose callee names a pack waits
// for the substitution; then receiver and args are element tokens.
constexpr int id(int x) { return x; }
constexpr int sum3(int a, int b, int c) { return a + b + c; }
consteval seq call_impl(seq r, seq a) { return ^^{ (\(r)).k * 100 + ::id(\(a)) }; }
consteval seq call2_impl(seq r, seq a) { return ^^{ ::sum3((\(r)).k, \(a)) }; }
struct F {
  int k;
  [[=std::meta::macro_expr(^^call_impl)]] friend decltype(auto) operator()(F, int) = default;
  [[=std::meta::macro_expr(^^call2_impl)]] friend decltype(auto) operator()(F, int, int) = default;
};

// Both an ordinary operator() and a macro.
consteval seq gcall_impl(seq, seq a) { return ^^{ 1000 + std::string_view(\(a)).size() }; }
struct G {
  int operator()(int x) const { return x + 1; }
  [[=std::meta::macro_expr(^^gcall_impl)]] friend decltype(auto) operator()(G, const char *) = default;
};

template <class T> int tcall(T f) { return f(5); }
template <class T, class... A> int tcallp(T f, A... a) { return f(a...); }
template <class... Fs> int callall(Fs... fs) { return (fs(1) + ...); }

int main() {
  if (outside() != 123 + 3000 + 20000) __builtin_abort();
  if (tcomma(L{1}, L{2}) != 12) __builtin_abort();
  if (right_cfold(L{1}, L{2}, L{3}).v != 33) __builtin_abort();
  if (left_cfold(L{1}, L{2}, L{3}).v != 123) __builtin_abort();
  if (ints() != 2) __builtin_abort();

  F f{3};
  if (f(5) != 305) __builtin_abort();
  if (f(1, 2) != 6) __builtin_abort();
  if (F{4}(1) != 401) __builtin_abort();
  G g;
  if (g(1) != 2) __builtin_abort();
  if (g("hi") != 1002) __builtin_abort();
  if (tcall(F{3}) != 305) __builtin_abort();
  if (tcall(G{}) != 6) __builtin_abort();
  if (tcallp(F{2}, 7) != 207) __builtin_abort();
  if (tcallp(F{2}, 7, 8) != 17) __builtin_abort();
  if (callall(F{2}, F{3}) != 201 + 301) __builtin_abort();
}
