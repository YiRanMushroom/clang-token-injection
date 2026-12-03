// Converted from gcc/testsuite/g++.dg/decorators/diag-reserved-names.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass -fproc-macro -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// Diagnostics show user-visible names (open-entity design: there are no
// prototypes and no transformed forms any more, so no reserved scopes or
// names can show): an error in the body of a decorated function template
// is one of its instantiation; an error in a macro declared by a decorator
// points at the decorator (combination test round 2).
// dg2lit: was { dg-prune-output "in token sequence injected here" }

#include <meta>

using namespace std::meta;
using seq = token_sequence;
consteval decorator_result same(info) { return keep(); }

struct A { int v = 4; };

// The decorated template is an ordinary template: an error in its body is
// one of the instantiation.
template <class T> @same int k(T t) { return t.nope; } // expected-error {{'struct A' has no member named 'nope'}}
// dg2lit: was { dg-bogus "__details_metafunction_generated" "" { target *-*-* } .-1 }
int u2 = k(A{}); // expected-note {{required from here}}

consteval decorator_result gen(info f) {
  return define_outside(^^{
    consteval seq \(id("m_", identifier_of(f)))(seq, seq a) { return ^^{ \^(f)(\(a), undeclared_name) }; } // expected-error {{'undeclared_name' was not declared}}
  });
}
@gen int g3(int); // expected-note {{macro 'm_g3' was declared by the result of the decorators here}}
int use3 = m_g3!(1); // expected-note {{in expansion of macro 'm_g3'}}
