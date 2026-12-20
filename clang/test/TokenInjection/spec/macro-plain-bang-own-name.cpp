// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify %s
// expected-no-diagnostics
//
// In the tokens a macro declared without '!' returns, the macro's own name
// is not a call again, whichever form called it: N or N!().
#include <meta>
using seq = std::meta::token_sequence;
consteval seq n_impl(seq, seq) { return ^^{ [] { int N = 4; return N; }() }; }
consteval N(...) = n_impl;
static_assert(N == 4);
static_assert(N!() == 4);

// Nor is a macro whose expansion the call is in.
consteval seq outer_impl(seq, seq) { return ^^{ Inner!() }; }
consteval Outer(...) = outer_impl;
consteval seq inner_impl(seq, seq) { return ^^{ [] { int Outer = 6, Inner = 1; return Outer + Inner; }() }; }
consteval Inner(...) = inner_impl;
static_assert(Outer!() == 7);
static_assert(Outer == 7);

// Outside the expansion the name is a call.
static_assert(N!() + N == 8);
