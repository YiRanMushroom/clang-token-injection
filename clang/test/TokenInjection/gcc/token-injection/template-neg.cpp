// Converted from gcc/testsuite/g++.dg/token-injection/template-neg.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// M6 — injection at instantiation: what does not work, and that errors carry both the instantiation and the injection context

#include <meta>

// The block's access applies to what it injects.
template <class T> class Acc {
  consteval { queue_injection(^^{ T priv() const { return 1; } }); }	// expected-note {{declared private here}}
public:
  consteval { queue_injection(^^{ T pub() const { return priv(); } }); }
};
int a1 = Acc<int>().pub();
// clang: Clang's wording of the access error.
int a2 = Acc<int>().priv();	// expected-error {{is a private member of}}

// In a class template, a template parameter pack is not visible by name in
// injected tokens. In a variadic function template, code a block injects may
// name the template's packs (fp).
template <class... Ts> struct Pk {
  // clang: Clang's wording; the initializer is then not a constant expression.
  consteval { queue_injection(^^{ static constexpr int n = sizeof...(Ts); }); }	// expected-error {{'Ts' does not refer to the name of a parameter pack}} expected-error {{constexpr variable 'n' must be initialized by a constant expression}}
  // expected-note@-1 {{in token sequence injected here}}
};
int pk = Pk<int, char>::n;	// expected-note {{in instantiation of template class 'Pk<int, char>' requested here}}

template <class... Ts> int fp(Ts... ts) {
  consteval { queue_injection(^^{ return (ts + ...); }); }
}
int fpv = fp(1, 2);

// A break outside a loop stays an error (inside one: template-loop-context.C).
template <class T> int lp(T n) {
  // clang: Clang's wording.
  if (n) { consteval { queue_injection(^^{ break; }); } }	// expected-error {{'break' statement not in loop or switch statement}}
  // expected-note@-1 {{in token sequence injected here}}
  return 0;
}
int lpv = lp(1);

// Ill-formed tokens are a hard error of the instantiation.
template <class T> struct Bad {
  consteval { queue_injection(^^{ typename T::type m; }); }	// expected-error {{is not a class, namespace, or enumeration}}
  // expected-note@-1 {{in token sequence injected here}}
};
Bad<int> bad;
struct HasType { using type = int; };
Bad<HasType> good;

// A template that is never instantiated queues nothing.
template <class U>
struct Unused {
  consteval { queue_injection(^^{ this is never parsed }); }
};
