// Converted from gcc/testsuite/g++.dg/token-injection/remove-use-neg.C by dg2lit.py
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fsyntax-only -verify -verify-ignore-unexpected=note %s
// A use of a member after std::meta::remove removed it is diagnosed where it happens, with a note where it was removed: splicing a reflection formed before (in an NSDMI, a member function body, at namespace scope, also of a static data member, a member function and a nested class), an entity token in an injected token sequence naming it; a member function body or an NSDMI parsed at the closing brace that names it gets the ordinary lookup error, with a note about the removal.  Nothing is checked at the time of the removal.
// dg2lit: was { dg-prune-output "in token sequence injected here" }

#include <meta>

using namespace std::meta;

struct C
{
  int p;
  static int sp;
  void f ();
  struct N { };
  static constexpr info rp = ^^p;
  static constexpr info rsp = ^^sp;
  static constexpr info rf = ^^f;
  static constexpr info rn = ^^N;
  consteval {
    remove (^^C::p);  // expected-note {{removed here}}
    remove (^^C::sp);  // expected-note {{removed here}}
    remove (^^C::f);  // expected-note {{removed here}}
    remove (^^C::N);  // expected-note {{removed here}}
  }
  int q = [: rp :];  // expected-error {{'C::p' was removed from 'C'}}
  void h ()
  {
    (void) this->[: rp :];  // expected-error {{'C::p' was removed from 'C'}}
    (void) [: rsp :];  // expected-error {{'C::sp' was removed from 'C'}}
    [: rf :] ();  // expected-error {{'void C::f()' was removed from 'C'}}
  }
};

struct D
{
  int m;
  int n;
  static constexpr info rm = ^^m;
  consteval { remove (^^D::m); }  // expected-note {{removed here}}
  consteval { queue_injection (^^{ int k = \(rm); }); }  // expected-error {{'D::m' was removed from 'D'}}
};

struct E
{
  struct In { };
  static constexpr info ri = ^^In;
  consteval { remove (^^E::In); }  // expected-note {{removed here}}
  consteval { queue_injection (^^{ \(ri) *p; }); }  // expected-error {{'struct E::In' was removed from 'E'}}
};

struct F
{
  int a;
  int b;
  int c = b;  // expected-error {{'b' was not declared in this scope}}
  int use () { return a; }  // expected-error {{'a' was not declared in this scope}}
  int qual () { return F::a + this->a; }  // expected-error {{'a' is not a member of 'F'}}
  // expected-error@-1 {{'struct F' has no member named 'a'}}
  consteval {
    remove (^^F::a);  // expected-note {{'F::a' was removed from 'F' here}}
    remove (^^F::b);  // expected-note {{'F::b' was removed from 'F' here}}
  }
};

constexpr info rp2 = C::rp;
int g (C &c) { return c.[: rp2 :]; }  // expected-error {{'C::p' was removed from 'C'}}
typename [: C::rn :] gn;  // expected-error {{'struct C::N' was removed from 'C'}}
