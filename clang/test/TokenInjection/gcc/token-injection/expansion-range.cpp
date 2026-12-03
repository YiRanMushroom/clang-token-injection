// Converted from gcc/testsuite/g++.dg/token-injection/expansion-range.C by dg2lit.py
// DG2LIT-MANUAL: dg-begin-multiline-output (caret/source-line output)
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fproc-macro -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// The range of an expression that has an expansion in it is formed with
// the call, not with the place where the expanded tokens are written
// (combination test, 2026-12-02).
#include <meta>
using seq = std::meta::token_sequence;

consteval seq hundred(seq, seq) { return ^^{ 100 }; }
consteval seq plus1(seq, seq) { return ^^{ + 1 }; }
consteval seq bad(seq, seq) { return ^^{ 100 + nullptr }; }
// expected-error@-1 {{invalid operands}}

static_assert(hundred!() == 200);
// expected-error@-1 {{static assertion failed}}
/* dg2lit-manual: { dg-begin-multiline-output "" }
 static_assert(hundred!() == 200);
               ~~~~~~~~~~~^~~~~~
   dg2lit-manual: { dg-end-multiline-output "" } */
// The left operand of the expanded + is outside of the expansion: the
// range starts at the call.
static_assert(1 plus1!() == 3);
// expected-error@-1 {{static assertion failed}}
/* dg2lit-manual: { dg-begin-multiline-output "" }
 static_assert(1 plus1!() == 3);
                 ~~~~~~~~~^~~~
   dg2lit-manual: { dg-end-multiline-output "" } */
int a = bad!();
/* The range is inside the literal.
   dg2lit-manual: { dg-begin-multiline-output "" }
 consteval seq bad(seq, seq) { return ^^{ 100 + nullptr }; }
                                          ~~~~^~~~~~~~~
   dg2lit-manual: { dg-end-multiline-output "" } */
// dg2lit: was { dg-prune-output "in expansion of macro" }
// dg2lit: was { dg-prune-output "the comparison reduces to" }
