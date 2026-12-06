// Converted from gcc/testsuite/g++.dg/token-injection/splice-basic.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -fproc-macro %s -o %t
// RUN: %t
// Macro expansions are spliced into the token stream like C macros (user
// decision 2026-12-02): the tokens of the expansion replace the tokens of
// the call and parsing goes on from where the call began.  An expansion is
// no longer one complete expression, statement or declaration.
#include <meta>
using seq = std::meta::token_sequence;

// A raw-token macro without a bracket.
consteval seq two_impl(seq, seq) { return ^^{ 1 + 1 }; } consteval two!(...) = two_impl;
static_assert(two! * 3 == 4);		// 1 + 1 * 3
static_assert((two!) * 3 == 6);

struct S { int v; };
consteval seq plus(seq r, seq) { return ^^{ \(r).v + }; } consteval plus!(this auto&&, ...) = plus;
consteval seq ty(seq r, seq) { return ^^{ decltype(\(r).v) }; } consteval ty!(this auto&&, ...) = ty;
consteval seq neg(seq r, seq) { return ^^{ - \(r).v }; } consteval neg!(this auto&&, ...) = neg;
consteval seq set(seq r, seq a) { return ^^{ \(r).v = \(a); }; } consteval set!(this auto&&, ...) = set;
consteval seq add(seq, seq a) { return ^^{ \(a) + \(a) }; } consteval add!(...) = add;
consteval seq radd(seq r, seq a) { return ^^{ \(r) + \(a) }; } consteval radd!(this auto&&, ...) = radd;
consteval seq brk(seq r, seq a) { return ^^{ if (\(r).v == \(a)) break; }; } consteval brk!(this auto&&, ...) = brk;
consteval seq decl(seq r, seq a) { return ^^{ int \(a) = \(r).v; }; } consteval decl!(this auto&&, ...) = decl;
consteval seq intty(seq, seq) { return ^^{ int }; } consteval intty!(...) = intty;
consteval seq empty(seq, seq) { return ^^{ }; } consteval empty!(...) = empty;
consteval seq open(seq, seq a) { return ^^{ ( \(a) + }; } consteval open!(...) = open;
consteval seq close(seq, seq a) { return ^^{ \(a) ) }; } consteval close!(...) = close;

// Partial expressions.
constexpr int f1(S s) { return s.plus!() 1; }
static_assert(f1(S{4}) == 5);
static_assert(add!(2) * 3 == 8);	// 2 + 2 * 3
static_assert(2 * open!(1) close!(2) == 6);

// A type.
constexpr int f2(S s) { s.ty!() x = 3; return x; }
static_assert(f2(S{4}) == 3);
intty!() g = 5;
static_assert(sizeof(intty!()) == sizeof(int));
struct C { intty!() m = 2; empty!(); empty!() };
static_assert(C{}.m == 2);

// After an operator.
constexpr int f3(S s) { return 10 * s.neg!(); }
static_assert(f3(S{4}) == -40);

// Statements; a `;` after a call whose expansion ends with `;` is dropped.
constexpr int f4(S s) { s.set!(7); s.set!(s.v + 1) return s.v; }
static_assert(f4(S{4}) == 8);
constexpr int f5() { int x = 0; two! * 3; x = two! * 5; return x; }
static_assert(f5() == 6);
constexpr int f6(S s) { int n = 0; for (;; ++n) { s.brk!(n); } return n; }
static_assert(f6(S{3}) == 3);
constexpr int f7(S s) { s.decl!(k); empty!(); empty!() return k + 1; }
static_assert(f7(S{3}) == 4);

// The receiver is the postfix expression to the left, as tokens.
constexpr int f8(S s) { return 2 * s.v.radd!(1); }	// 2 * s.v + 1
static_assert(f8(S{3}) == 7);
constexpr int f9(S s) { return (s.v + 1).radd!(2).radd!(3) * 2; }	// (s.v + 1) + 2 + 3 * 2
static_assert(f9(S{0}) == 9);

int main() { return g - 5; }
