// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify %s

// A std::meta::exception that escapes a macro's implementation: with the
// default where() the error is at the call (the operator, for an operator
// macro) and a note at the throw; a where() the thrower gives is used.

#include <meta>
using namespace std::meta;
using seq = token_sequence;

consteval seq fails_impl(seq, seq) { // expected-note {{the exception is about 'fails_impl', declared here}}
  throw exception(u8"cannot expand fails!", ^^fails_impl); // expected-note {{thrown here}}
}
consteval fails!(...) = fails_impl;
int a = fails!(); // expected-error {{cannot expand fails!}} expected-note {{in call to 'fails_impl(}}

struct P { int v; };
consteval seq plus_impl(seq, seq) { // expected-note {{the exception is about 'plus_impl', declared here}}
  throw exception(u8"cannot add", ^^plus_impl); // expected-note {{thrown here}}
}
consteval operator+(P, P) = plus_impl;
constexpr P p{1};
int b = (p
         + // expected-error {{cannot add}} expected-note {{in call to 'plus_impl(}}
         p);

constexpr int given_here = 1; // #given
consteval seq given_impl(seq, seq) { // expected-note {{the exception is about 'given_impl', declared here}}
  throw exception(u8"given place", ^^given_impl, source_location_of(^^given_here));
}
consteval given!(...) = given_impl;
int c = given!(); // expected-note {{in call to 'given_impl(}}
// expected-error@#given {{given place}}
