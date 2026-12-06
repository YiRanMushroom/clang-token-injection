// Converted from gcc/testsuite/g++.dg/decorators/adv-local-define-outside-neg.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass -Wno-vexing-parse -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// Adversarial round 1, rule 12: what define_outside declares at block scope
// is local to the block; a function cannot be defined there.
// dg2lit: was { dg-prune-output "in token sequence injected here" }

#include <meta>
using namespace std::meta;

consteval decorator_result out(info d) {
  return define_outside(^^{ auto \(id(identifier_of(d), "_outside")) = [] { return 7; }; });
}
consteval decorator_result out_fn(info d) {
  return define_outside(^^{ int \(id(identifier_of(d), "_fn"))() { return 7; } });	// expected-error {{a function-definition is not allowed here}}
}

int f() {
  @out struct L { int v; };
  @out_fn struct K { int v; };
  return L_outside();
}
int g() { return L_outside(); }		// expected-error {{'L_outside' was not declared in this scope}}

// An explicit namespace keeps working.
consteval decorator_result out_ns(info d) {
  return define_outside(^^{ int \(id(identifier_of(d), "_ns"))() { return 9; } }, ^^::);
}
int h() {
  @out_ns struct Q { };
  return Q_ns();
}
int i() { return Q_ns(); }
