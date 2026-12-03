// Converted from gcc/testsuite/g++.dg/token-injection/splice-operator.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -fproc-macro %s -o %t
// RUN: %t
// The operator form of expression macros splices (user decision
// 2026-12-02): the tokens from the first token of the left operand (the
// operator for a prefix operator) to the last token of the right operand
// are replaced and parsing goes on from there.  The selection is made on
// the parse before the expansion and stands; macro authors parenthesize.
#include <meta>
using seq = std::meta::token_sequence;

// A parenthesized expansion behaves like an expression.
struct V { int v; };
consteval seq add_impl(seq r, seq a) { return ^^{ V{(\(r)).v + (\(a)).v} }; }
[[=std::meta::macro_expr(^^add_impl)]] decltype(auto) operator+(V, V) = default;
static_assert((V{1} + V{2}).v == 3);
static_assert((V{1} + V{2} + V{3} + V{4}).v == 10);

// An unparenthesized one takes part in the surrounding expression.
struct W { int v; };
consteval seq sub_impl(seq r, seq a) { return ^^{ \(r).v - \(a).v }; }
[[=std::meta::macro_expr(^^sub_impl)]] decltype(auto) operator-(W, W) = default;
constexpr W w5{5}, w3{3};
static_assert(2 * (w5 - w3) == 4);
static_assert(10 - (w5 - w3) == 8);
static_assert((w5 - w3) * 4 == 8);
static_assert(w5 - w3 == 2);

// Unary, subscript, postfix, compound assignment.
consteval seq neg_impl(seq r, seq) { return ^^{ 0 - \(r).v }; }
[[=std::meta::macro_expr(^^neg_impl)]] decltype(auto) operator-(W) = default;
static_assert(-w5 * 2 == -10);		// 0 - w5.v * 2
consteval seq idx_impl(seq r, seq a) { return ^^{ \(r).v * 10 + \(a) }; }
struct X { int v; [[=std::meta::macro_expr(^^idx_impl)]] friend decltype(auto) operator[](const X&, int) = default; };
constexpr X x4{4};
static_assert(x4[2] == 42 and x4[2] * 2 == 44);	// x4.v * 10 + 2 * 2
consteval seq inc_impl(seq r, seq) { return ^^{ \(r).v + 1 }; }
[[=std::meta::macro_expr(^^inc_impl)]] decltype(auto) operator++(W, int) = default;
static_assert(w5++ * 2 == 7);		// w5.v + 1 * 2
consteval seq asg_impl(seq r, seq a) { return ^^{ \(r).v = \(a) }; }
struct Y { int v; [[=std::meta::macro_expr(^^asg_impl)]] friend decltype(auto) operator+=(Y&, int) = default; };
constexpr int fy() { Y y{1}; y += 2 + 3; return y.v; }
static_assert(fy() == 5);

// Operators produced by an expansion select operator macros again.
struct R { int v; };
consteval seq mul_impl(seq r, seq a) { return ^^{ (\(r) + \(a)) }; }
consteval seq radd_impl(seq r, seq a) { return ^^{ ((\(r)).v + (\(a)).v) }; }
[[=std::meta::macro_expr(^^mul_impl)]] decltype(auto) operator*(R, R) = default;
[[=std::meta::macro_expr(^^radd_impl)]] decltype(auto) operator+(R, R) = default;
static_assert(R{1} * R{2} == 3);

int main() {}
