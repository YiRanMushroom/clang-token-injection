// Converted from gcc/testsuite/g++.dg/token-injection/macro-exception-chain.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fproc-macro -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// An exception thrown by the innermost macro of a chain: the error is at
// the call of that macro and the chain names it (combination test,
// 2026-12-02).
#include <meta>
using seq = std::meta::token_sequence;
consteval seq inner(seq, seq a) { if (a.size() > 1) throw "inner! takes one token"; return a; }
consteval seq outer(seq, seq a) { return ^^{ inner!(\(a) \(a)) }; }	// expected-error {{uncaught exception}}
// expected-note@-1 {{in expansion of macro 'inner'}}
int v = outer!(3);	// expected-note {{in expansion of macro 'outer'}}
// At the outermost level the error is at the call.
int w = inner!(1 2);	// expected-error {{uncaught exception}}
