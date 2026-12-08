// Converted from gcc/testsuite/g++.dg/decorators/at-runtime-neg.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// std::meta::at_runtime errors: outside an evaluation that may have effects; errors in the statements are reported at the tokens, with the place of the call

#include <meta>

using namespace std::meta;

constexpr bool b1 = (at_runtime(^^{ }), true);  // expected-error {{must be initialized by a constant expression}} expected-note@*:* {{'at_runtime' not evaluated from 'consteval' block}}

// clang: the error is at the consteval block that queued the code (M8),
// with a note at the tokens.
consteval { // expected-error {{use of undeclared identifier 'undeclared_thing'}} expected-note {{in code queued by at_runtime here}}
  at_runtime(^^{
    undeclared_thing ();
  });
}
