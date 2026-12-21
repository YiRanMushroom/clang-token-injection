// Converted from gcc/testsuite/g++.dg/token-injection/template-function-template-nondependent-block.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// P4380R1 §2.3 — a consteval block inside a function template that depends on no template parameter
// A consteval block in a template runs at the definition, once; the code
// after it sees what it injected (spec 3a.3).
// expected-no-diagnostics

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
  return v * factor;
}
