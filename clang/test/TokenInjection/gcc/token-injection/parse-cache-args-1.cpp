// Converted from gcc/testsuite/g++.dg/token-injection/parse-cache-args-1.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -fproc-macro %s -o %t
// RUN: %t
// Parse cache: the arguments of an expression macro are parsed to select
// the declaration.  Where the expansion has the tokens of one argument
// whole, that parsed argument is used: it means what it meant at the call.

#include <meta>

using seq = std::meta::token_sequence;

int calls;
int tick(int v) { ++calls; return v; }
int sum(int a, int b) { return a + b; }

// args whole: each argument is its own parsed expression.
consteval seq add_impl(seq, seq args) { return ^^{ sum(\(args)) }; }
[[=std::meta::macro_expr(^^add_impl)]] decltype(auto) add(int, int) = default;

// One piece of split_commas whole.  An argument is one operand: a + b
// times c is (a + b) * c.
consteval seq mul_impl(seq, seq args) {
  auto p = std::meta::split_commas(args);
  return ^^{ \(p[0]) * \(p[1]) };
}
[[=std::meta::macro_expr(^^mul_impl)]] decltype(auto) mul(int, int) = default;

// An argument used twice is evaluated twice; one that is not used is not
// evaluated.
consteval seq dup_impl(seq, seq args) {
  auto p = std::meta::split_commas(args);
  return ^^{ (\(p[0]) + \(p[0])) };
}
[[=std::meta::macro_expr(^^dup_impl)]] decltype(auto) dup(int, int) = default;

// Every whole occurrence is one operand, not only the first.
consteval seq sq_impl(seq, seq args) { return ^^{ \(args) * \(args) }; }
[[=std::meta::macro_expr(^^sq_impl)]] decltype(auto) sq(int) = default;
static_assert(sq!(1 + 2) == 9);
template <int N> constexpr int sq_dep = sq!(N + 2);
static_assert(sq_dep<1> == 9);

// In a lambda in the expansion.
consteval seq later_impl(seq, seq args) { return ^^{ [&] { return \(args); } }; }
[[=std::meta::macro_expr(^^later_impl)]] decltype(auto) later(int) = default;

// The object of a member-style call and the arguments.
struct box {
  int v;
  consteval static seq scaled_impl(seq receiver, seq args) {
    return ^^{ (\(receiver).v * \(args)) };
  }
  [[=std::meta::macro_expr(^^scaled_impl)]] friend decltype(auto) scaled(const box&, int) = default;
};
box make(int v) { ++calls; return box{v}; }

template <class T>
int in_template(T t) {
  return add!(tick(t) + 1, tick(2) + 1) + mul!(t + 1, t + 2);
}

int main() {
  if (add!(tick(1) + 0, tick(2) + 0) != 3 or calls != 2) __builtin_abort();
  int a = 1, b = 2, c = 3;
  if (mul!(a + b, c + 1) != 12) __builtin_abort();
  calls = 0;
  if (dup!(tick(4) + 0, tick(5) + 0) != 8 or calls != 2) __builtin_abort();
  int k = 1;
  auto f = later!(k + 1);
  k = 10;
  if (f() != 11) __builtin_abort();
  calls = 0;
  if (make(3).scaled!(a + b) != 9 or calls != 1) __builtin_abort();
  calls = 0;
  if (in_template(5) != 9 + 42 or calls != 2) __builtin_abort();
}
