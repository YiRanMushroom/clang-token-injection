// Converted from gcc/testsuite/g++.dg/token-injection/macro-expr-operator-unary.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fproc-macro -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// P4380R1 §3.4, project form (macro_expr) — macro_expr on unary operator declarations (prefix, postfix, member and non-member)
// PROJECT DESIGN (milestones-r1.md M8, operator form).
// Operand passing (user decision 2026-12-01): the operand's tokens are the
// receiver and args is empty, for a member operator or not, prefix or
// postfix.  Prefix and postfix ++ are different declarations; an
// implementation shared by both cannot tell them apart.

#include <concepts>
#include <meta>

using seq = std::meta::token_sequence;

struct V { int x; };

consteval auto neg_impl(seq receiver, seq args) -> seq {
  if (not args.empty()) throw "a unary operator passes no args";
  return ^^{ ::V{-(\(receiver)).x} };
}
consteval auto not_impl(seq receiver, seq) -> seq { return ^^{ ((\(receiver)).x == 0) }; }
consteval auto deref_impl(seq receiver, seq) -> seq { return ^^{ ((\(receiver)).x) }; }
consteval auto count_impl(seq receiver, seq args) -> seq { return ^^{ \(receiver.size() + 10 * args.size()) }; }

[[=std::meta::macro_expr(^^neg_impl)]] decltype(auto) operator-(V) = default;
[[=std::meta::macro_expr(^^not_impl)]] decltype(auto) operator!(V) = default;

struct W {
  int x;
  [[=std::meta::macro_expr(^^deref_impl)]] friend decltype(auto) operator*(const W&) = default;
  [[=std::meta::macro_expr(^^count_impl)]] friend decltype(auto) operator~(const W&) = default;
  [[=std::meta::macro_expr(^^count_impl)]] friend decltype(auto) operator++(W&, int) = default;
  [[=std::meta::macro_expr(^^count_impl)]] friend decltype(auto) operator++(W&) = default;
};

constexpr V v{3};
static_assert((-v).x == -3);
static_assert((- -v).x == 3);
static_assert(not !v and !V{0});
static_assert(std::same_as<decltype(-v), V>);

constexpr W w{5};
static_assert(*w == 5);
static_assert(std::same_as<decltype(*w), const int&>);  // ((w).x) is an lvalue
static_assert(~w == 1);                 // receiver: w
static_assert(~W{1} == 4);              // receiver: W { 1 }
static_assert(~(w) == 3);               // receiver: ( w ) — the operand as written
W m{0};
static_assert(m++ == 1);                // receiver: m
static_assert(++m == 1);

// The binary `-` is not declared: only the unary one expands.
V e1 = v - v;

// expected-error-re@-2 {{no match for 'operator-' in 'v - v' {{.}}operand types are 'const V' and '}}
