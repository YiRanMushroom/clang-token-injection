// Converted from gcc/testsuite/g++.dg/token-injection/template-lazy-bodies-neg.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// M6 — the body of a member function injected into a class template specialization is parsed only when the function is needed, like the definition of a member written in the template

// dg2lit: was { dg-prune-output "In injected member" }

#include <meta>

template <class T> struct W {
  T v;
  consteval {
    queue_injection(^^{
      void sort() { v.no_such_member(); }		// expected-error {{request for member 'no_such_member'}}
      void never() { v.also_missing(); }
      auto deduced() { return v.missing_too(); }	// expected-error {{request for member 'missing_too'}}
      static constexpr int cx() { return T::nope; }	// expected-error-re {{{{('nope' is not a member of 'int'|is not a class)}}}}
    });
    // expected-note@-6 {{in token sequence injected here}}
  }
};

W<int> w;			// fine: no body is needed
W<long> w2;

void use() {
  w.sort();			// expected-note {{required from here}}
}
decltype(w.deduced()) d;	// expected-note {{required from here}}
constexpr int c = W<int>::cx();	// expected-note {{required from here}}

// An explicit instantiation definition needs every body.
template <class T> struct E {
  T v;
  consteval { queue_injection(^^{ void f() { v.bad_in_explicit(); } }); }	// expected-error {{request for member 'bad_in_explicit'}}
  // expected-note@-1 {{in token sequence injected here}}
};
E<int> e;
template struct E<int>;		// expected-note {{required from here}}

// A virtual function is needed when the vtable is.
template <class T> struct V {
  T v;
  consteval { queue_injection(^^{ virtual void g() { v.bad_in_virtual(); } }); }	// expected-error {{request for member 'bad_in_virtual'}}
  // expected-note@-1 {{in token sequence injected here}}
  // expected-note@-2 {{required from here}}
};
V<int> vobj;
