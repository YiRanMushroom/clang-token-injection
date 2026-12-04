// Converted from gcc/testsuite/g++.dg/token-injection/interp-info-other.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// Interpolation of class types (user decision 2026-12-02): a class convertible to int only, or to info only explicitly, is not interpolable (2026-12-04: no value tokens; the error says what \( ) takes); an ambiguous conversion to info is the usual ambiguity error

#include <meta>

using namespace std::meta;

struct to_int {
  int v;
  constexpr operator int() const { return v; }
};
struct explicit_handle {
  info r;
  consteval explicit operator info() const { return r; }
};
struct A { info r; consteval operator info() const { return r; } };
struct B { info r; consteval operator info() const { return r; } };
struct AB : A, B { };

consteval token_sequence f1() { return ^^{ \(to_int{9}) }; }  // expected-error {{takes a token sequence, a token or a reflection, not a value of type 'to_int'}}
consteval token_sequence f2() { return ^^{ \(explicit_handle{^^int}) }; }  // expected-error {{takes a token sequence, a token or a reflection, not a value of type 'explicit_handle'}}
// clang: the ambiguous conversion is diagnosed in <meta> (below), GCC: at the
// call.
consteval token_sequence f3() { return ^^{ \(AB{{^^int}, {^^long}}) }; }
consteval token_sequence f4() { return ^^{ \(static_cast<info>(explicit_handle{^^int})) }; }

constexpr token_sequence r1 = f1(); // expected-error {{must be initialized by a constant expression}}
constexpr token_sequence r2 = f2(); // expected-error {{must be initialized by a constant expression}}
constexpr token_sequence r3 = f3(); // expected-error {{must be initialized by a constant expression}}
static_assert(f4() == ^^{ \(^^int) });

// expected-error@*:* {{conversion from 'AB' to 'info' (aka 'std::meta::info') is ambiguous}}
