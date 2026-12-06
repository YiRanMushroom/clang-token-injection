// Converted from gcc/testsuite/g++.dg/decorators/adv-no-entity-diag.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// Adversarial round 1, bug 8 (reproducers 13, 31): declarations that
// declare no entity get a diagnostic that says so, as decorated
// declarations and as the first declaration of the tokens of a replace.
// dg2lit: was { dg-prune-output "in token sequence injected here" }

#include <meta>
using namespace std::meta;

consteval decorator_result d(info) { return keep(); }

namespace M { int f(int) { return 1; } }
@d using M::f;			// expected-error {{a using-declaration cannot be decorated}}
@d using namespace M;		// expected-error {{a using-directive cannot be decorated}}
template <class T> struct X { T t; };
@d template struct X<int>;	// expected-error {{an explicit instantiation cannot be decorated}}
@d static_assert(true);		// expected-error {{a static_assert-declaration cannot be decorated}}

struct Base { int g() { return 2; } };
consteval decorator_result to_using(info m) { return replace(^^{ using Base::\(id(identifier_of(m))); }); }
struct S2 : Base { @to_using int g() { return 3; } };	// expected-error {{must begin with a declaration of 'g'}}
// expected-note@-1 {{they begin with a using-declaration, which does not declare 'g'}}

consteval decorator_result to_friend(info f) {
  return replace(^^{ friend int \(id(identifier_of(f)))(struct S1) { return 7; } });
}
struct S1 { @to_friend int f() { return 1; } };	// expected-error {{must begin with a declaration of 'f'}}
// expected-note@-1 {{they begin with a friend declaration}}
// dg2lit: was { dg-bogus "a decorator must be followed by a declaration" "" { target *-*-* } 0 }
// dg2lit: was { dg-bogus "decorators on friend declarations" "" { target *-*-* } 0 }
