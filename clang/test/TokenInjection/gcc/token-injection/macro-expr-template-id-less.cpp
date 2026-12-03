// Converted from gcc/testsuite/g++.dg/token-injection/macro-expr-template-id-less.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -fproc-macro -Wno-parentheses %s -o %t
// RUN: %t
// name < ... > ! ( is a macro call with a template-id only if the name can
// be that of a template: a < b > !(c) with a variable a is (a < b) > (!c),
// as a < b > (c) is (a < b) > (c).

#include <meta>

using seq = std::meta::token_sequence;

template <int N>
consteval seq plus_impl(seq, seq args) { return ^^{ (\(args) + \(N)) }; }
template <int N>
[[=std::meta::macro_expr(^^plus_impl<N>)]] decltype(auto) plus(int) = default;

enum { e0, e1 };

struct S {
  int m = 1;
  bool f(int b, bool c) { return m < b > !(c); }
};

bool g(int p, int b, bool c) { return p < b > !(c); }

int main() {
  int a = 1, b = 2;
  bool c = false;
  // (1 < 2) > (!false) is true > true.
  bool r = a < b > !(c);
  if (r) __builtin_abort();
  c = true;
  r = a < b > !(c);
  if (!r) __builtin_abort();
  if (!g(1, 2, true) or !S().f(2, true)) __builtin_abort();
  if (!(e0 < b > !(c))) __builtin_abort();
  // A template is still a macro call.
  if (plus<2>!(a) != 3) __builtin_abort();
  constexpr int two = 2;
  if (plus<two>!(a) != 3) __builtin_abort();
}
