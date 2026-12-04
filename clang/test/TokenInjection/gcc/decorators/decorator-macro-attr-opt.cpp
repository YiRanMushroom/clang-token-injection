// Converted from gcc/testsuite/g++.dg/decorators/decorator-macro-attr-opt.C by dg2lit.py
// DG2LIT-MANUAL: dg-do selector "target { { i?86-*-linux* x86_64-*-linux* } && lp64 }"
// DG2LIT-MANUAL: dg-final scan-assembler (dump/assembler scan)
// DG2LIT-MANUAL: dg-final scan-assembler-not (dump/assembler scan)
// DG2LIT-MANUAL: dg-final scan-not-hidden (dump/assembler scan)
// DG2LIT-MANUAL: dg-final scan-hidden (dump/assembler scan)
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -fdecorators -O2 -Xclang -fvisibility=hidden -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// Attributes from decorator macros that must hold when optimizing, with
// -fvisibility=hidden: used keeps unreferenced internal functions and
// variables (the variable's varpool node exists before its decorators
// run), noinline keeps a call to a small function, visibility("default")
// exports a function, a variable and the members of a class.

#include <meta>

using namespace std::meta;
using seq = token_sequence;

consteval seq used(seq, info) { return ^^{ [[gnu::used]] }; }
consteval seq noinl(seq, info) { return ^^{ [[gnu::noinline]] }; }
consteval seq exported(seq, info) { return ^^{ __attribute__((visibility("default"))) }; }

@used static void u_fn() { }
@used static int u_var = 4;
static int not_used = 5;
// dg2lit: was { dg-final { scan-assembler "_ZL4u_fnv:" } }
// dg2lit: was { dg-final { scan-assembler "_ZL5u_var:" } }
// dg2lit: was { dg-final { scan-assembler-not "_ZL8not_used:" } }

@noinl int n_fn(int x) { asm volatile ("" ::: "memory"); return x + 8; }
int call_it(int x) { return n_fn(x); }
// dg2lit: was { dg-final { scan-assembler "(call|jmp)\[ \t\]+_Z4n_fni" } }

@exported int e_fn() { return 1; }
@exported int e_var = 2;
@exported struct EC { int m(); };
int EC::m() { return 3; }
int plain() { return 4; }
// dg2lit: was { dg-final { scan-not-hidden "_Z4e_fnv" } }
// dg2lit: was { dg-final { scan-not-hidden "e_var" } }
// dg2lit: was { dg-final { scan-not-hidden "_ZN2EC1mEv" } }
// dg2lit: was { dg-final { scan-hidden "_Z5plainv" } }
