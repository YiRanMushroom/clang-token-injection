// Converted from gcc/testsuite/g++.dg/decorators/at-runtime-neg.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// std::meta::at_runtime errors: outside an evaluation that may have effects; errors in the statements are reported at the tokens, with the place of the call

#include <meta>

using namespace std::meta;

constexpr bool b1 = (at_runtime(^^{ }), true);  // expected-error {{'at_runtime' not evaluated from 'consteval' block}}

consteval {
  at_runtime(^^{
    undeclared_thing ();  // expected-error {{'undeclared_thing' was not declared}}
  });  // expected-note@-2 {{in code queued by at_runtime here}}
}
