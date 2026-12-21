// Spec 11.5: a discarded member that is part of the class's layout (a
// non-static data member, an anonymous union, a virtual function) is removed
// when the member list of its class ends, before the class is complete. Its
// other processing (on_finalize) still runs.
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -fsyntax-only -Xclang -verify %s
#include <meta>
#include <string>
#include <type_traits>
using namespace std::meta;

consteval decorator_result dis(info) { return discard(); }

// The spec's examples.
struct C { @dis int data; int y; };
static_assert(sizeof(C) == sizeof(int));
static_assert(nonstatic_data_members_of(^^C, access_context::unchecked()).size() == 1);
int c_data(C c) { return c.data; } // expected-error {{no member named 'data' in 'C'}}

struct B { constexpr virtual int f() const { return 1; } };
struct D : B { @dis constexpr int f() const override { return 2; } };
static_assert(D{}.f() == 1); // B::f is the final overrider

// A class whose only virtual function is discarded is not polymorphic.
struct E { @dis virtual void g(); int x; };
static_assert(!std::is_polymorphic_v<E> && sizeof(E) == sizeof(int));

// An anonymous union, with the names of its members.
struct U { @dis union { int a; float b; }; int y; };
static_assert(sizeof(U) == sizeof(int));
int u_a(U u) { return u.a; } // expected-error {{no member named 'a' in 'U'}}

// A member of an anonymous union.
struct V { union { @dis double big; int small; }; };
static_assert(sizeof(V) == sizeof(int));

// The members of a specialization.
template <class T> struct TT { @dis T data; int y; };
static_assert(sizeof(TT<double>) == sizeof(int));

// Its on_finalize still runs.
consteval void seen(info m) {
  warning_at(^^{ x }[0], std::string("finalized: ") + std::string(identifier_of(m))); // #seen
}
consteval decorator_result fin(info) { return on_finalize(^^seen); }
struct F { @fin @dis int gone; int y; }; // expected-warning@#seen {{finalized: gone}}
static_assert(sizeof(F) == sizeof(int));

// Outside a class, an anonymous union is hidden with the names of its members.
@dis static union { int na; };
int use_na() { return na; } // expected-error {{use of undeclared identifier 'na'}}

// A member that is not part of the layout is hidden after its processing.
struct S { @dis static constexpr int k = 1; @dis void h(); int y; };
static_assert(sizeof(S) == sizeof(int));
int s_k() { return S::k; } // expected-error {{no member named 'k' in 'S'}}

// A reflection taken before names a member the class does not have.
struct K { @dis int data; int y; static constexpr info r = ^^data; };
int k_data(K k) { return k.[:K::r:]; } // expected-error {{'data' is not a member of 'K'; it was removed from the class}}
int K::*k_ptr = &[:K::r:];              // expected-error {{'data' is not a member of 'K'; it was removed from the class}}
struct DB { virtual int f() const { return 1; } };
struct DD : DB { @dis int f() const override { return 2; } static constexpr info rf = ^^f; };
int dd_f(DD d) { return d.[:DD::rf:](); } // expected-error {{'f' is not a member of 'DD'; it was removed from the class}}
