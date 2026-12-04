// Converted from gcc/testsuite/g++.dg/decorators/decorator-macro-attr-linkage.C by dg2lit.py
// DG2LIT-MANUAL: dg-do selector "target { { i?86-*-linux* x86_64-*-linux* } && lp64 }"
// DG2LIT-MANUAL: dg-final scan-hidden (dump/assembler scan)
// DG2LIT-MANUAL: dg-final scan-assembler (dump/assembler scan)
// DG2LIT-MANUAL: dg-final scan-assembler-not (dump/assembler scan)
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -fdecorators -O0 -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// Attributes from decorator macros that matter to the linker: the macro's
// expansion is applied to the open entity with cplus_decl_attributes when
// the decorators run (a function before its body, a variable after its
// initializer, a class at its closing brace).  visibility, section, used,
// weak, abi_tag, always_inline.

#include <meta>

using namespace std::meta;
using seq = token_sequence;

consteval seq hidden(seq, info) { return ^^{ [[gnu::visibility("hidden")]] }; }
consteval seq protect(seq, info) { return ^^{ __attribute__((visibility("protected"))) }; }
consteval seq section(seq, info t) {
  return is_function(t) ? ^^{ [[gnu::section(".text.mine")]] }
			: ^^{ [[gnu::section(".data.mine")]] };
}
consteval seq used(seq, info) { return ^^{ [[gnu::used]] }; }
consteval seq weak(seq, info) { return ^^{ [[gnu::weak]] }; }
consteval seq tagged(seq, info) { return ^^{ [[gnu::abi_tag("x")]] }; }
consteval seq inl(seq, info) { return ^^{ [[gnu::always_inline]] }; }

// visibility
@hidden void h_fn() { }
@hidden void h_decl();
void h_decl() { }
@hidden int h_var = 1;
@protect int p_fn() { return 1; }
@hidden struct HC { void m(); static int s; };
void HC::m() { }
int HC::s = 2;
// dg2lit: was { dg-final { scan-hidden "_Z4h_fnv" } }
// dg2lit: was { dg-final { scan-hidden "_Z6h_declv" } }
// dg2lit: was { dg-final { scan-hidden "h_var" } }
// dg2lit: was { dg-final { scan-assembler "\\.protected\[ \t\]+_Z4p_fnv" } }
// dg2lit: was { dg-final { scan-hidden "_ZN2HC1mEv" } }
// dg2lit: was { dg-final { scan-hidden "_ZN2HC1sE" } }

// section
@section void s_fn() { }
@section int s_var = 3;
// dg2lit: was { dg-final { scan-assembler "\\.section\[ \t\]+\\.text\\.mine" } }
// dg2lit: was { dg-final { scan-assembler "\\.section\[ \t\]+\\.data\\.mine" } }

// used: unreferenced internal entities are still emitted
@used static void u_fn() { }
@used static int u_var = 4;
// dg2lit: was { dg-final { scan-assembler "_ZL4u_fnv:" } }
// dg2lit: was { dg-final { scan-assembler "_ZL5u_var:" } }

// weak
@weak void w_fn() { }
@weak int w_var = 5;
// dg2lit: was { dg-final { scan-assembler "\\.weak\[ \t\]+_Z4w_fnv" } }
// dg2lit: was { dg-final { scan-assembler "\\.weak\[ \t\]+w_var" } }

// abi_tag: in the mangled name
@tagged void t_fn() { }
@tagged int t_var = 6;
// dg2lit: was { dg-final { scan-assembler "_Z4t_fnB1xv:" } }
// dg2lit: was { dg-final { scan-assembler "_Z5t_varB1x:" } }

// always_inline: inlined even at -O0 (noinline and used at -O2:
// decorator-macro-attr-opt.C)
@inl inline int i_fn() { return 7; }
int call_it() { return i_fn(); }
// dg2lit: was { dg-final { scan-assembler-not "call\[ \t\]+_Z4i_fnv" } }
