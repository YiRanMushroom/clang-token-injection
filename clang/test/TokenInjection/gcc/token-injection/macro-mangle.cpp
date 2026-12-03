// Converted from gcc/testsuite/g++.dg/token-injection/macro-mangle.C by dg2lit.py
// DG2LIT-MANUAL: dg-final scan-assembler (dump/assembler scan)
// DG2LIT-MANUAL: dg-final scan-assembler-not (dump/assembler scan)
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fproc-macro -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// The mangling of a macro call that waits for the instantiation in a
// signature depends only on the call as written (KNOWN_ISSUES 209):
//   u 12__macro_call X <callee> E [Lj <count> E Ly <hash> E <entity>*]
//     [X <argument> E]* E
// The receiver is the object expression (fp_: the first parameter), the
// unparsed tokens of a raw-token macro are hashed (FNV-1a 64 of their
// spelling with single spaces), the parsed arguments of an expression
// macro are expressions.
#include <meta>
using seq = std::meta::token_sequence;
struct A { int v = 3; int w = 4; };
consteval seq getv(seq r, seq) { return ^^{ (\(r)).v }; }
consteval seq pick(seq r, seq a) { return ^^{ (\(r)).\(a) }; }
consteval seq pickp(seq r, seq a) { return ^^{ (\(r))->\(a) }; }
consteval auto inc_impl(seq, seq args) -> seq { return ^^{ (\(args)) + 1 }; }
[[=std::meta::macro_expr(^^inc_impl)]] decltype(auto) inc(int) = default;
namespace ns {
  [[=std::meta::macro_expr(^^inc_impl)]] decltype(auto) inc2(int) = default;
}

// Some calls before, so that numbering would differ.
template <class T> auto before(T t) -> decltype(t.getv!(1 2));

template <class T> auto f(T t) -> decltype(t.getv!()) { return t.v; }
template <class T> auto g(T t) -> decltype(t.pick!(v)) { return t.v; }
template <class T> auto h(T t) -> decltype(t.pick!(w)) { return t.w; }
template <class T> auto p(T *t) -> decltype(t->pickp!(w)) { return t->w; }
template <class T> auto k(T t) -> decltype(inc!(t)) { return t + 1; }
template <class T> auto q(T t) -> decltype(ns::inc2!(t)) { return t + 1; }

// A redeclaration has the same call.
template <class T> auto f(T t) -> decltype(t.getv!());

int use ()
{
  A a;
  return f (a) + g (a) + h (a) + p (&a) + k (1) + q (2);
}

// No tokens.
// dg2lit: was { dg-final { scan-assembler "_Z1fI1AEDTu12__macro_callXdtfp_4getvELj0ELy14695981039346656037EEET_:" } }
// One token each, different spelling, different hash.
// dg2lit: was { dg-final { scan-assembler "_Z1gI1AEDTu12__macro_callXdtfp_4pickELj1ELy12638203693230065161EEET_:" } }
// dg2lit: was { dg-final { scan-assembler "_Z1hI1AEDTu12__macro_callXdtfp_4pickELj1ELy12638202593718436950EEET_:" } }
// dg2lit: was { dg-final { scan-assembler "_Z1pI1AEDTu12__macro_callXptfp_5pickpELj1ELy12638202593718436950EEEPT_:" } }
// Expression macro: the argument is an expression.
// dg2lit: was { dg-final { scan-assembler "_Z1kIiEDTu12__macro_callX3incEXfp_EEET_:" } }
// dg2lit: was { dg-final { scan-assembler "_Z1qIiEDTu12__macro_callXsr2nsE4inc2EXfp_EEET_:" } }
// dg2lit: was { dg-final { scan-assembler-not "__macro_call\[0-9\]" } }
