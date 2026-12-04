// RUN: %clang_cc1 -std=c++26 -freflection -fexperimental-new-constant-interpreter -fsyntax-only \
// RUN:   -Wno-unused-value -verify %s
//
// Ported from GCC g++.dg/reflect/consteval-only-member-read.C (P4101 consteval-only values): the
// dg- directives are replaced by -verify expectations of Clang's diagnostics,
// which are on the lines of GCC's.



// The result object of an immediate invocation of consteval-only class type
// may not be used outside an immediate context ([expr.const.const]), even if
// only a non-consteval-only member is read from it.

#include <meta>

struct S { std::meta::info r; int i; };
struct P { int i; };
consteval S mk () { return {^^int, 1}; }
consteval P mkp () { return {2}; }

void f () { int k = mk ().i; (void) k; } // expected-error {{'k' is initialized with a consteval-only value but is not declared constexpr}} // expected-note {{a reflection is a consteval-only value (subobject r)}}
void take (int);
void f2 () { take (mk ().i); } // expected-error {{consteval-only value outside an immediate function context}} // expected-note {{a reflection is a consteval-only value (subobject r)}}
void f3 () { (void) mk ().i; } // expected-error {{consteval-only value outside an immediate function context}} // expected-note {{a reflection is a consteval-only value (subobject r)}}

constexpr int k0 = mk ().i;
int k1 = mk ().i;
consteval int g () { return mk ().i; }
template <class T> constexpr int h () { return mk ().i; }
static_assert (h<int> () == 1);

void
ok ()
{
  int k = mkp ().i;
  constexpr int k2 = mk ().i;
  (void) k;
  (void) k2;
}
