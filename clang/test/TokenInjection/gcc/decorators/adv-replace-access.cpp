// Converted from gcc/testsuite/g++.dg/decorators/adv-replace-access.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// Adversarial round 1, rule 8 (bug 4; reproducer 05): access-specifiers in
// the tokens of a member's replacement apply to the declarations after
// them in the tokens, not to the members written after the replaced one.
// The tokens may begin with an access-specifier.
// dg2lit: was { dg-prune-output "in token sequence injected here" }

#include <meta>
using namespace std::meta;

consteval decorator_result to_public(info m) {
  return replace(^^{ public: int \(id(identifier_of(m))); });
}
class C {
  @to_public int a;
  int b = 2;			// expected-note {{declared private here}}
};
int get_a(C c) { return c.a; }
int get_b(C c) { return c.b; }	// expected-error {{private within this context}}

consteval decorator_result to_private(info m) {
  return replace(^^{ int \(id(identifier_of(m))); private: int hidden; });
}
struct D {
  @to_private int a;
  int b = 3;
};
int get_db(D d) { return d.b + d.a; }
int get_dh(D d) { return d.hidden; }	// expected-error {{private within this context}}
