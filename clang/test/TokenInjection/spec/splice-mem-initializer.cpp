// A splice-type-specifier, with or without 'typename', is a mem-initializer-id
// as it is a base-specifier: it initializes that base, or delegates when it
// names the class itself. An interpolated reflection of a base in injected
// tokens means what [: r :] means there.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection \
// RUN:   -fsyntax-only -Xclang -verify %s

#include <meta>

struct B {
  int v;
  constexpr B(int x) : v(x) {}
};

struct D : [:^^B:] { constexpr D(int x) : B(x) {} };
struct E : B { constexpr E(int x) : [:^^B:](x) {} };
struct G : B { constexpr G(int x) : typename [:^^B:](x) {} };

// Out of the class, and with braces.
struct H : B { constexpr H(int x); };
constexpr H::H(int x) : [:^^B:]{x} {}

// The class itself: a delegating constructor.
struct Del {
  int v;
  constexpr Del(int x) : v(x) {}
  constexpr Del() : [:^^Del:](7) {}
};

// In a template, a base that depends on a template parameter.
template <class T> struct J : T { constexpr J(int x) : [:^^T:](x) {} };

// Injected: \(^^B) names the base.
struct I : B {
  consteval { std::meta::queue_injection(^^{ constexpr I(int x) : \(^^B)(x) {} }); }
};

static_assert(D(1).v == 1);
static_assert(E(2).v == 2);
static_assert(G(3).v == 3);
static_assert(H(4).v == 4);
static_assert(Del().v == 7);
static_assert(J<B>(5).v == 5);
static_assert(I(6).v == 6);

// 'typename' before a name qualified by a splice is an error, as for a base.
namespace N { struct C { constexpr C(int) {} }; }
struct K : N::C {
  K(int x) : typename [:^^N:]::C(x) {} // expected-error {{'typename' is redundant; base classes are implicitly types}}
};
