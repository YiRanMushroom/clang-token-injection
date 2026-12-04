// Converted from gcc/testsuite/g++.dg/decorators/decorator-macro-attr-layout.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -fdecorators -Wunused -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// Attributes from decorator macros on a class take effect before its
// layout (the class decorators run at the closing brace, before
// finish_struct): packed, alignas, aligned.  deprecated and maybe_unused on
// functions, variables and classes.

#include <meta>

using namespace std::meta;
using seq = token_sequence;

consteval seq packed(seq, info) { return ^^{ [[gnu::packed]] }; }
consteval seq align(seq args, info) { return ^^{ alignas(\tokens(args)) }; }
consteval seq aligned(seq args, info) { return ^^{ [[gnu::aligned(\tokens(args))]] }; }
consteval seq old(seq, info) { return ^^{ [[deprecated("use the new one")]] }; }
consteval seq unused(seq, info) { return ^^{ [[maybe_unused]] }; }

@packed struct P { char c; int i; };
static_assert(sizeof(P) == 1 + sizeof(int) && alignof(P) == 1);

@align{16} struct A16 { int i; };
static_assert(alignof(A16) == 16 && sizeof(A16) == 16);

@aligned{32} struct G32 { char c; };
static_assert(alignof(G32) == 32);

struct Outer {
  @packed struct In { char c; long l; };
  In in;
};
static_assert(sizeof(Outer::In) == 1 + sizeof(long));

@align{64} int a64;
// clang: alignof of an expression is a GNU extension in Clang too, with a
// warning.
static_assert(alignof(a64) == 64); // expected-warning {{GNU extension}}

@old int f_old() { return 1; }
@old int v_old = 2;
@old struct C_old { };
int use = f_old()	// expected-warning {{'f_old' is deprecated: use the new one}} clang: Clang names the function
	  + v_old;	// expected-warning {{'v_old' is deprecated: use the new one}}
C_old c_old;		// expected-warning {{'C_old' is deprecated: use the new one}}

@unused static int f_unused() { return 1; }
@unused static int v_unused = 3;
void g() {
  @unused int local = 1;
}
