// recon/spec/behavior.md 2.4, example 2: names in tokens parsed at an instantiation: visible at the template definition, plus ADL.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

#include <meta>
using namespace std::meta;
using seq = token_sequence;

template <class T>
struct V {
  consteval { queue_injection(^^{ int f() { return later(); } }); }   // expected-error {{use of undeclared identifier 'later'}}
};
int later();
int r = V<int>{}.f();          // error (reported in the tokens, above): later() was not declared when V was defined
