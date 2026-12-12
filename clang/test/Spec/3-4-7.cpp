// recon/spec/behavior.md 3.4, example 7: a @std::meta::macro function is the declaration name!(...): chosen only when nothing more exact accepts.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify %s

// expected-no-diagnostics
#include <meta>
using seq = std::meta::token_sequence;
using namespace std::meta;

@std::meta::macro consteval seq dual(seq, seq) { return ^^{ 10 }; }
consteval seq dual_impl(seq, seq)              { return ^^{ 20 }; }
consteval dual!(int) = dual_impl;

// Changed for the check: constexpr.
constexpr int d1 = dual!(1);       // 20: dual!(int) is more exact
constexpr int d2 = dual!(int);     // 10: `int` is not an expression; only dual!(...) accepts
static_assert(d1 == 20);
static_assert(d2 == 10);
