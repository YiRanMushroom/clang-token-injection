// recon/spec/behavior.md 3.5, example 2 (P3294 89891be): a macro declaration may be a member of a class (named through the class) or a friend (found through a receiver or an operand of that class).

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify %s

#include <meta>
using seq = std::meta::token_sequence;
using namespace std::meta;

// Added: the two implementations.
consteval seq make_impl(seq, seq a) { return ^^{ (\(a)) + 10 }; }
consteval seq describe_impl(seq, seq) { return ^^{ 5 }; }

struct S {
  consteval make!(int) = make_impl;                // a member:  S::make!(1)
  friend consteval describe!(this const S&) = describe_impl;
};
S s;
auto a = S::make!(1);        // OK
auto b = s.describe!();      // OK: found through the type of the receiver s
static_assert(S::make!(1) == 11);
static_assert(s.describe!() == 5);
// Added: a plain call is found by ordinary lookup only.
auto c = describe!(s);       // expected-error {{there is no macro 'describe!'}}
