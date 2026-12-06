// Converted from gcc/testsuite/g++.dg/decorators/adv-local-define-outside.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass %s -o %t
// RUN: %t
// Adversarial round 1, rule 12 (reproducers 08, 08b): define_outside from
// the decorators of a declaration at block scope (a local class, a local
// variable, a member of a local class) lands in the enclosing block after
// that declaration.

#include <meta>
using namespace std::meta;

consteval decorator_result out(info d) {
  return define_outside(^^{ auto \(id(identifier_of(d), "_outside")) = [] { return 7; }; });
}
consteval void fin(info d) { queue_injection(^^{ int \(id(identifier_of(d), "_fin")) = 8; }); }
consteval decorator_result later(info) { return on_finalize(^^fin); }

int f() {
  @out struct L { int v; };
  @later int y = 2;
  int x = 1;
  struct M { @out int m; };
  return L_outside() + y_fin + m_outside() + x;	// 7 + 8 + 7 + 1
}

int L_outside() { return 100; }		// not taken by the one in f

int main() {
  if (f() != 23 || L_outside() != 100)
    __builtin_abort ();
}
