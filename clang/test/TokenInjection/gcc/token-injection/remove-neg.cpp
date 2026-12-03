// Converted from gcc/testsuite/g++.dg/token-injection/remove-neg.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// std::meta::remove errors.  It removes only annotations, and only of the entity whose decorator is running: a member, a namespace-scope function or variable, the class itself get the error that points to discard and replace (also from the entity's own decorator); a member of a complete class, a base class relationship, a namespace, an enumerator, a value and the null reflection are refused; an annotation removed twice; remove outside an evaluation that may have effects.

#include <meta>

using namespace std::meta;

struct A { int x; };  // expected-note {{'A::x' declared here}}

struct B : A
{
  int b;  // expected-note {{'B::b' declared here}}
  enum E { e1 };
  consteval { remove (^^std::meta); }  // expected-error {{a namespace cannot be removed}}
  consteval { remove (^^e1); }  // expected-error {{an enumerator cannot be removed}}
  consteval { remove (reflect_constant (3)); }  // expected-error {{needs a reflection of an annotation}}
  consteval { remove (info ()); }  // expected-error {{cannot remove a null reflection}}
  consteval { remove (^^b); }  // expected-error {{'std::meta::remove' removes only annotations; to remove 'B::b' use 'return discard();' or 'replace' in a decorator of its declaration}}
  consteval { remove (^^A::x); }  // expected-error {{removes only annotations; to remove 'A::x'}}
};

struct B2 : A { };
consteval { remove (bases_of (^^B2, access_context::unchecked ())[0]); }  // expected-error {{a direct base class relationship cannot be removed}}

void ns_fn (int);  // expected-note {{declared here}}
consteval { remove (^^ns_fn); }  // expected-error {{removes only annotations; to remove 'void ns_fn(int)'}}

// Even the entity's own decorator.
consteval decorator_result self (info e) { remove (e); return keep (); }  // expected-error {{removes only annotations; to remove 'struct S'}}
@self struct S { };  // expected-note {{'struct S' declared here}}

struct C
{
  int m;
  static constexpr bool b = (remove (^^m), true);  // expected-error {{'remove' not evaluated from 'consteval' block}}
};

struct tag { int v; };
consteval decorator_result twice (info e)
{
  info a = annotations_of (e)[0];
  remove (a);  // expected-note {{removed here}}
  remove (a);  // expected-error {{the annotation was already removed}}
  return keep ();
}
@twice struct [[=tag{1}]] D { };

// dg2lit: was { dg-prune-output "in 'constexpr' expansion" }
