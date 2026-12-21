// recon/spec/behavior.md 3.4, example 8: a @std::meta::macro function declares name!(...), so a declaration of the same name with a written type cannot be found with it (no mixing).

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

#include <meta>
using seq = std::meta::token_sequence;
using namespace std::meta;

@std::meta::macro consteval seq dual(seq, seq) { return ^^{ 10 }; }
consteval seq dual_impl(seq, seq)              { return ^^{ 20 }; }
consteval dual!(int) = dual_impl;
int d1 = dual!(1);       // expected-error {{argument 1 of the call of macro 'dual!' is '...' in a declaration found for the call and has a written type in another}}
