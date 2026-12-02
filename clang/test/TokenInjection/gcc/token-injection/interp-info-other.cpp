// Converted from gcc/testsuite/g++.dg/token-injection/interp-info-other.C by dg2lit.py
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fsyntax-only -verify -verify-ignore-unexpected=note %s
// Interpolation of class types (user decision 2026-12-02): a class convertible to int only, or to info only explicitly, keeps today's behaviour (not a token); an ambiguous conversion to info is the usual ambiguity error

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

consteval token_sequence f1() { return ^^{ \(to_int{9}) }; }  // expected-error {{'to_int' cannot become a token}}
consteval token_sequence f2() { return ^^{ \(explicit_handle{^^int}) }; }  // expected-error {{'explicit_handle' cannot become a token}}
consteval token_sequence f3() { return ^^{ \(AB{{^^int}, {^^long}}) }; }  // expected-error {{called in a constant expression}}
consteval token_sequence f4() { return ^^{ \(static_cast<info>(explicit_handle{^^int})) }; }

constexpr token_sequence r1 = f1();
constexpr token_sequence r2 = f2();
constexpr token_sequence r3 = f3();
static_assert(f4() == ^^{ \(^^int) });

// expected-error@*:* {{conversion from 'AB' to 'std::meta::info' is ambiguous}}
