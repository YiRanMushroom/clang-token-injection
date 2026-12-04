// Converted from gcc/testsuite/g++.dg/token-injection/bracketless-early-return.C by dg2lit.py
// XFAIL: *
// clang: the constant evaluation of a 'return' out of a statement expression
// clang: is not supported by Clang (either evaluator: "this use of statement
// clang: expressions is not supported in a constant expression"), whatever
// clang: the macros expand to; ticket T2-STMTEXPR-RETURN.
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -fproc-macro -Wno-pedantic %s -o %t
// RUN: %t
// Rust-style early return with a bracketless chain, std::optional and
// `return`.
#include <meta>
#include <optional>
using seq = std::meta::token_sequence;

// expr.unwrap_or_return!()  gives the value or returns nullopt early.
consteval seq unwrap_or_return(seq receiver, seq) {
  return ^^{ ({ auto&& t_ = \(receiver); if (!t_) return std::nullopt; *t_; }) };
}
// expr.checked!  is  check(expr).
consteval seq checked(seq receiver, seq) { return ^^{ (check(\(receiver))) }; }

constexpr std::optional<int> check(int i) { if (i % 2) return std::nullopt; return i; }
constexpr std::optional<int> half(int i) { if (i % 2) return std::nullopt; return i / 2; }

constexpr std::optional<int> quarter(int i) {
  int h = half(i).unwrap_or_return!();
  int q = half(h).unwrap_or_return!;
  return q;
}
static_assert(quarter(8) == 2 and !quarter(6) and !quarter(3));

constexpr std::optional<int> even_half(int i) {
  auto r = i.checked!.unwrap_or_return!() / 2;
  return r;
}
static_assert(even_half(8) == 4 and !even_half(5));

template <class T> constexpr std::optional<int> tquarter(T i) {
  auto h = half(i).unwrap_or_return!();
  return half(h).unwrap_or_return!;
}
static_assert(tquarter(8) == 2 and !tquarter(6));

int main() {
  if (quarter(16) != 4 || quarter(2)) __builtin_abort();
}
