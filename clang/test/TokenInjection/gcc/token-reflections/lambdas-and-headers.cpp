// Converted from gcc/testsuite/g++.dg/token-reflections/lambdas-and-headers.C by dg2lit.py
// XFAIL: *
// clang: needs the token reflection functions (T7-REC).
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -ftoken-reflections -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// project extension X1 — text of an included header counts; lambdas; bodies that contain token sequence literals

#include <meta>
#include <utility>

consteval std::meta::token_sequence body(std::meta::info f) { return body_tokens_of(function_body_of(f)); }
consteval bool has_body(std::meta::info f) {
  try { return body(f).size() >= 2; }
  catch (const std::meta::exception&) { return false; }
}

// A function from a textually included header has a body in this TU.
static_assert(has_body(^^std::exchange<int, int>));

// DECIDED: the operator() of a closure type is a function like any other.
constexpr auto lam = [](int x) { return x + 1; };
static_assert(body(^^decltype(lam)::operator()) == ^^{ { return x + 1; } });

// A lambda in a template: the instantiated closure gives the tokens as written.
template <class T> constexpr auto tlam = [](T x) { return x + T(2); };
static_assert(body(^^decltype(tlam<int>)::operator()) == ^^{ { return x + T(2); } });

// A body containing a token sequence literal with an interpolation: the
// tokens are returned as written, the interpolation has not happened.
consteval std::meta::token_sequence gen(int n) { return ^^{ int v = \(n); }; }
static_assert(has_body(^^gen));
static_assert(body(^^gen).size() == 15);
static_assert(body(^^gen)[2] == ^^{ ^^ });
// The same body written as a nested literal: its inner interpolator is left
// for the inner literal (M2, innermost rule), so the two are equal.
static_assert(body(^^gen) == ^^{ { return ^^{ int v = \(n); }; } });
