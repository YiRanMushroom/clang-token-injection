// RUN: %clang_cc1 -std=c++26 -freflection -fexperimental-new-constant-interpreter -fsyntax-only \
// RUN:   -Wno-unused-value -verify %s
//
// Ported from GCC g++.dg/reflect/consteval-only-escalated.C (P4101 consteval-only values): the
// dg- directives are replaced by -verify expectations of Clang's diagnostics,
// which are on the lines of GCC's.



// A call to an immediate-escalated function template that yields a
// consteval-only value is not allowed outside an immediate context.

#include <meta>

using std::meta::info;

template <class T> constexpr info t1 () { return ^^T; }
consteval info refl () { return ^^int; }
consteval bool use (info r) { return r == ^^int; }

void f () { (void) t1<int> (); } // expected-error {{consteval-only value outside an immediate function context}} // expected-note {{a reflection is a consteval-only value}}
void g () { (void) refl (); } // expected-error {{consteval-only value outside an immediate function context}} // expected-note {{a reflection is a consteval-only value}}

void
ok ()
{
  bool b = use (t1<int> ());
  constexpr info r = t1<long> ();
  (void) use (r);
  (void) b;
}

consteval void ok2 () { (void) t1<int> (); }
