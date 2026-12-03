// Converted from gcc/testsuite/g++.dg/decorators/annotate-inject-neg.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// An on_finalize metafunction of a per-instantiation decorator may only change its own class: injecting into a namespace is an error (without -fdecorator-eager-instantiation); queue_injection (cls, ...) adds only members that do not change the complete class (deferred class completion); injecting into another class is an error

#include <meta>

using namespace std::meta;

consteval void to_namespace_fin(info cls) {
  queue_injection(^^{ int injected_global; });  // expected-error {{a decorator that runs per instantiation may only change its own class}}
}
consteval std::meta::decorator_result to_namespace(std::meta::info) { return std::meta::on_finalize(^^to_namespace_fin); }
template <class T> @to_namespace struct A { T v; };
A<int> a;

consteval void member_fin(info cls) {
  queue_injection(cls, ^^{ int extra; });  // expected-error-re {{cannot add a non-static data member to the complete class {{.}}B<int>{{.}}}}
}
consteval std::meta::decorator_result member(std::meta::info) { return std::meta::on_finalize(^^member_fin); }
template <class T> @member struct B { T v; };  // expected-note {{complete since it was instantiated}}
B<int> b;

struct Other { };
consteval void other_fin(info cls) {
  queue_injection(^^Other, ^^{ friend void f(Other); });  // expected-error {{allowed only from a decorator of that class}}
}
consteval std::meta::decorator_result other(std::meta::info) { return std::meta::on_finalize(^^other_fin); }
@other struct C { };

// A consteval block may not add to a complete class (only the class's own
// decorators may, from on_finalize).
consteval { queue_injection(^^Other, ^^{ friend void g(Other); }); }	// expected-error {{'Other' is complete; only its own decorators can still add to it}}

// dg2lit: was { dg-prune-output "injects into the class" }
// dg2lit: was { dg-prune-output "in token sequence injected here" }
