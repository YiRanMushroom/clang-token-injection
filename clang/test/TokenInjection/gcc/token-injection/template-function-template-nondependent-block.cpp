// Converted from gcc/testsuite/g++.dg/token-injection/template-function-template-nondependent-block.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// P4380R1 §2.3 — a consteval block inside a function template that depends on no template parameter
// DECIDED (follows GCC): every consteval block written in a template is
// evaluated once per instantiation, also when it depends on no template
// parameter.  What it injects exists only in the instantiation, so the
// template's own code cannot name it; code that needs the injected names
// has to be injected too.

#include <meta>

template <class T>
T scaled(T v) {
  consteval { queue_injection(^^{ int factor = 3; }); }
  consteval { queue_injection(^^{ return v * factor; }); }
}
int i = scaled(2);
double d = scaled(1.5);

template <class T>
T scaled2(T v) {
  consteval { queue_injection(^^{ int factor = 3; }); }
  // clang: Clang words the error differently.
  return v * factor;       // expected-error {{use of undeclared identifier 'factor'}}
}
