// Converted from gcc/testsuite/g++.dg/decorators/adv-discard-enum-neg.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// Adversarial round 1, rule 7: the enumerators of a discarded unscoped
// enumeration are not found any more.
// dg2lit: was { dg-prune-output "in token sequence injected here" }

#include <meta>
using namespace std::meta;

consteval decorator_result dis(info) { return discard(); }
@dis enum E { A = 1, B };
int a = A;			// expected-error {{'A' was not declared in this scope}}
