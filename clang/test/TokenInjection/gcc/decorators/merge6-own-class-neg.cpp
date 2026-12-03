// Converted from gcc/testsuite/g++.dg/decorators/merge6-own-class-neg.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// Without -fdecorator-eager-instantiation a decorator that runs per
// instantiation may only change its own class (annotate's rule), also when
// it returns a decorator_result: define_outside from a decorator attached by
// on_instantiation or from an on_finalize of a decorator after the template-head is
// an error.  queue_injection in a decorator that returns a result is
// define_outside (this test used to check that it was an error).  A
// decorator that returns a token_sequence is an error (open-entity: no
// redefine, no token_sequence shorthand).

#include <meta>

using namespace std::meta;

consteval decorator_result out(info) { return define_outside(^^{ int o1; }); }

consteval decorator_result attach(info) { return on_instantiation(^^out); }
@attach template <class T> struct S { T v; }; // expected-error {{may only change its own class}}
S<int> s;

consteval decorator_result run_out(info) { return on_finalize(^^out); }
template <class T> @run_out struct R { T v; }; // expected-error {{may only change its own class}}
R<int> r;

consteval decorator_result inj(info) {
  queue_injection(^^{ int zz; });
  return keep();
}
@inj int k();

consteval token_sequence inj_ts(info p) {
  queue_injection(^^{ int zz2; });
  return declaration_tokens_of(p);
}
@inj_ts int k2(); // expected-error {{a decorator must return 'std::meta::decorator_result', not 'std::meta::token_sequence'}}
int use_zz = zz;

// dg2lit: was { dg-prune-output "use a partial specialization" }
