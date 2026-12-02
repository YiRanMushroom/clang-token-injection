// Converted from gcc/testsuite/g++.dg/token-injection/remove-neg.C by dg2lit.py
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fsyntax-only -verify -verify-ignore-unexpected=note %s
// std::meta::remove errors: a member of a class that is already complete (with a note where it was completed, also for a specialization), a base class relationship, a namespace, a class that is not a member, an enumerator, a value, the null reflection, a member removed before, an annotation removed before, a nested class that is being defined, a member of an anonymous union, a namespace-scope function (outside its own decorators), and remove outside an evaluation that may have effects.

#include <meta>

using namespace std::meta;

struct A { int x; };  // expected-note {{'A' completed here}}

struct B : A
{
  int b;
  int c;
  enum E { e1 };
  union { int u1; long u2; };
  consteval { remove (^^std::meta); }  // expected-error {{a namespace cannot be removed}}
  consteval { remove (^^B); }  // expected-error {{'struct B' is not a member of a class and cannot be removed}}
  consteval { remove (^^A::x); }  // expected-error {{cannot remove a member of a class that is already complete}}
  consteval { remove (^^e1); }  // expected-error {{an enumerator cannot be removed}}
  consteval { remove (reflect_constant (3)); }  // expected-error {{needs a reflection of an annotation or of a member of a class}}
  consteval { remove (info ()); }  // expected-error {{cannot remove a null reflection}}
  consteval { remove (^^u1); }  // expected-error {{a member of an anonymous union or struct cannot be removed}}
  static constexpr info rb = ^^b;
  consteval { remove (rb); }  // expected-note {{removed here}}
  consteval { remove (rb); }  // expected-error {{'B::b' was already removed from 'B'}}
  struct I
  {
    consteval { remove (^^I); }  // expected-error {{cannot remove 'B::I' while it is being defined}}
  };
};  // expected-note {{'B' completed here}}

struct B2 : A { };
consteval { remove (bases_of (^^B2, access_context::unchecked ())[0]); }  // expected-error {{a direct base class relationship cannot be removed}}
consteval { remove (^^B::c); }  // expected-error {{cannot remove a member of a class that is already complete}}

template <class T> struct Tmpl { T t; };
Tmpl<int> ti;  // expected-note {{'Tmpl<int>' completed here}}
consteval { remove (^^Tmpl<int>::t); }  // expected-error {{cannot remove a member of a class that is already complete}}

void ns_fn (int);
consteval { remove (^^ns_fn); }  // expected-error {{cannot remove 'void ns_fn(int)' here: a namespace-scope function can only be removed by its own decorators}}
int ns_var;
consteval { remove (^^ns_var); }  // expected-error {{cannot remove 'ns_var' here: a namespace-scope variable can only be removed by its own decorators}}

struct C
{
  int m;
  static constexpr bool b = (remove (^^m), true);  // expected-error {{'remove' not evaluated from 'consteval' block}}
};

struct tag { int v; };
struct [[=tag{1}]] D { };
constexpr info d0 = annotations_of (^^D)[0];
consteval { remove (d0); }  // expected-note {{removed here}}
consteval { remove (d0); }  // expected-error {{the annotation was already removed}}
