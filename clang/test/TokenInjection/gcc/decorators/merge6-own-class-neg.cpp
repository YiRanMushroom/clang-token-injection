// Converted from gcc/testsuite/g++.dg/decorators/merge6-own-class-neg.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// A decorator that runs per instantiation may change more than its own
// class, also without -fdecorator-eager-instantiation (user decision of
// 2026-12-02; this test used to check that it was an error): define_outside
// from a decorator attached by on_instantiation or from an on_finalize of a
// decorator after the template-head declares the entity at the
// instantiation, and code after it uses it.  queue_injection in a decorator that returns a result is
// define_outside (this test used to check that it was an error).  A
// decorator that returns a token_sequence is an error (open-entity: no
// redefine, no token_sequence shorthand).

#include <meta>

using namespace std::meta;

consteval decorator_result out(info) { return define_outside(^^{ int o1; }); }
consteval decorator_result out2(info) { return define_outside(^^{ int o2; }); }

consteval decorator_result attach(info) { return on_instantiation(^^out); }
@attach template <class T> struct S { T v; };
S<int> s;
int use_o1 = o1;

consteval decorator_result run_out(info) { return on_finalize(^^out2); }
template <class T> @run_out struct R { T v; };
R<int> r;
int use_o2 = o2;

consteval decorator_result inj(info) {
  queue_injection(^^{ int zz; });
  return keep();
}
@inj int k();

consteval token_sequence inj_ts(info p) {
  queue_injection(^^{ int zz2; });
  return declaration_tokens_of(p);
}
@inj_ts int k2(); // expected-error {{a decorator must return 'std::meta::decorator_result', not}} clang: the type is printed as written
int use_zz = zz;

