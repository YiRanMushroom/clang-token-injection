// Converted from gcc/testsuite/g++.dg/token-injection/interp-nested-literal.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// P4380R1 §3.10 — a token sequence literal written inside another one: an
// interpolator belongs to the innermost literal around it.  The inner
// literal is plain tokens of the outer one, its interpolators included;
// they are parsed and evaluated when the inner literal is.

#include <meta>
#include <string_view>
using namespace std::literals;

constexpr auto outer = ^^{ constexpr auto inner = ^^{ a b }; };
static_assert(outer != ^^{ a b });

// A literal used inside an interpolator's expression is an ordinary nested
// expression and is evaluated with it.
static_assert(^^{ x \tokens(^^{ y z }) } == ^^{ x y z });
static_assert(^^{ \tokens(^^{ \tokens(^^{ deep }) }) } == ^^{ deep });

// Interpolator inside the inner literal: not evaluated, not even parsed,
// by the outer one.
consteval std::meta::token_sequence gen(int n) {
  return ^^{ auto t = ^^{ \id("v"sv, n) }; };
}
static_assert(gen(1) == gen(2));
static_assert(gen(1) != ^^{ auto t = ^^{ v1 }; });
static_assert(gen(1).size() == 14);
static_assert(^^{ ^^{ \(not_declared_anywhere) } }.size() == 7);
static_assert(^^{ ^^{ \(a) } } == ^^{ ^^{ \(a) } });
static_assert(^^{ ^^{ \(a) } } != ^^{ ^^{ \(b) } });

// The interpolators of the outer literal are still its own.
consteval std::meta::token_sequence both(int n) {
  return ^^{ \(std::meta::reflect_constant(n)) ^^{ \(n) ^^{ \(n) } } \(std::meta::reflect_constant(n)) };
}
static_assert(both(1) != both(2));
static_assert(both(1).size() == 16);

consteval {
  __report_tokens(both(7));   // expected-note {{token sequence: std::meta::reflect_constant(7) ^^{ \(n) ^^{ \(n) } } std::meta::reflect_constant(7)}}
}
