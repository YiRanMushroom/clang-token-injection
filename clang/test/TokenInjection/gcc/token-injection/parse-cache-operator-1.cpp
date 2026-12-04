// Converted from gcc/testsuite/g++.dg/token-injection/parse-cache-operator-1.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// XFAIL: *
// (expression and operator macros in templates: T2-OPER-TMPL)
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -fproc-macro %s -o %t
// RUN: %t
// Operator form: the left (or only) operand is the receiver, the right
// operand is args, like a.f!(b); the parse cache applies to both: an operand
// pasted whole is the parsed operand, in a template as well.

#include <meta>

using seq = std::meta::token_sequence;

struct N { int v; };
int calls;
N mk(int v) { ++calls; return N{v}; }

// k + 1 pasted next to * is still the operand k + 1.
consteval seq assign_impl(seq receiver, seq args) {
  return ^^{ (\(receiver).v = \(args) * 2) };
}
consteval seq index_impl(seq receiver, seq args) {
  return ^^{ (\(receiver).v + \(args) * 2) };
}
// Each operand used once: evaluated once.  The left one used twice:
// evaluated twice.
consteval seq add_impl(seq receiver, seq args) {
  return ^^{ ::N{\(receiver).v + \(args).v} };
}
consteval seq sub_impl(seq receiver, seq args) {
  return ^^{ ::N{\(receiver).v + \(receiver).v - \(args).v} };
}
consteval seq neg_impl(seq receiver, seq args) {
  if (not args.empty()) throw "a unary operator has no args";
  return ^^{ ::N{-\(receiver).v} };
}
// In a lambda in the expansion.
consteval seq lazy_impl(seq receiver, seq args) {
  return ^^{ [&] { return \(receiver).v ? \(receiver).v : \(args).v; } };
}

struct M {
  int v;
  friend consteval operator=(M&, int) = assign_impl;
  friend consteval operator[](M&, int) = index_impl;
};
consteval operator+(N, N) = add_impl;
consteval operator-(N, N) = sub_impl;
consteval operator-(N) = neg_impl;
consteval operator||(N, N) = lazy_impl;

template <class T, class U>
int in_template(T m, U n, int k) {
  m = k + 1;
  int r = m.v * 1000 + m[k + 1] * 10;
  calls = 0;
  r += (mk(1) + n).v + (-n).v;
  return r + calls;
}

int main() {
  M m{0};
  int k = 3;
  m = k + 1;
  if (m.v != 8) __builtin_abort();
  if (m[k + 1] != 16) __builtin_abort();

  if ((mk(1) + mk(2)).v != 3 or calls != 2) __builtin_abort();
  calls = 0;
  if ((mk(5) - mk(2)).v != 8 or calls != 3) __builtin_abort();
  calls = 0;
  if ((-mk(4)).v != -4 or calls != 1) __builtin_abort();
  calls = 0;
  if ((mk(1) + mk(2) + mk(3)).v != 6 or calls != 3) __builtin_abort();

  N zero{0}, seven{7};
  auto f = zero || seven;
  if (f() != 7) __builtin_abort();
  zero.v = 2;
  if (f() != 2) __builtin_abort();

  // m.v = 8; m[4] = 16; (1 + 5) + (-5) = 1; one call of mk.
  if (in_template(M{0}, N{5}, 3) != 8000 + 160 + 1 + 1) __builtin_abort();
}
