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

// Template parameter packs and function parameter packs are visible by name
// in injected tokens: the block runs at the definition, where they are
// template code.
template <class... Ts> struct Pk {
  consteval { queue_injection(^^{ static constexpr int n = sizeof...(Ts); }); }
};
static_assert(Pk<int, char>::n == 2);
template <class... Ts> constexpr int fp(Ts... ts) {
  consteval { queue_injection(^^{ return (ts + ...); }); }
}
static_assert(fp(1, 2) == 3);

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
  consteval { queue_injection(^^{ typename T::type m; }); }	// expected-error {{type 'int' cannot be used prior to '::' because it has no members}}
  // expected-note@-1 {{in token sequence injected here}}
};
Bad<int> bad;
struct HasType { using type = int; };
Bad<HasType> good;

// The block runs at the definition, also in a template that is never
// instantiated.
template <class U>
struct Unused {
  consteval { queue_injection(^^{ this is never parsed }); }	// expected-error {{expected member name or ';' after declaration specifiers}}
};
