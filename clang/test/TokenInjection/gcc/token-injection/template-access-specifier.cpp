// Converted from gcc/testsuite/g++.dg/token-injection/template-access-specifier.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// M6 — an access-specifier in tokens injected into a class template lasts until the next access-specifier written in the template, as it does outside templates

#include <meta>

template <class T> struct S {
  T a;						// public
  consteval { queue_injection(^^{ private: T inj; }); }
  T b;						// expected-note {{private}}
  struct Tag {};				// expected-note {{private}}
  consteval { queue_injection(^^{ T inj2; }); }	// expected-note {{private}}
  static T f() { return T(); }			// expected-note {{private}}
public:
  T c;
  consteval { queue_injection(^^{ T inj3; protected: }); }
  T d;						// expected-note {{protected}}
public:
  T e;
};

// The same class written without a template.
struct N {
  int a;
  consteval { queue_injection(^^{ private: int inj; }); }
  int b;					// expected-note {{private}}
public:
  int c;
};

void use(S<int> s, N n) {
  s.a = 1;
  s.b = 1;		// expected-error {{private within this context}}
  S<int>::Tag t;	// expected-error {{private within this context}}
  s.inj2 = 1;		// expected-error {{private within this context}}
  S<int>::f();		// expected-error {{private within this context}}
  s.c = 1;
  s.inj3 = 1;
  s.d = 1;		// expected-error {{protected within this context}}
  s.e = 1;
  n.a = 1;
  n.b = 1;		// expected-error {{private within this context}}
  n.c = 1;
}
