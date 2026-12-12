// recon/spec/behavior.md 3.5, example 2: a macro declaration may be a member of a class (named through the class) or a friend (found through arguments of that class).

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify %s

// expected-no-diagnostics
#include <meta>
using seq = std::meta::token_sequence;
using namespace std::meta;

// Added: the two implementations.
consteval seq make_impl(seq, seq a) { return ^^{ (\(a)) + 10 }; }
consteval seq describe_impl(seq, seq) { return ^^{ 5 }; }

struct S {
  consteval make!(int) = make_impl;                // a member:  S::make!(1)
  friend consteval describe!(const S&) = describe_impl;
};
S s;
auto a = S::make!(1);        // OK
auto b = describe!(s);       // OK: found through the type of s
static_assert(S::make!(1) == 11);
static_assert(describe!(s) == 5);
