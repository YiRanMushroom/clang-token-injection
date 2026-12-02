// Converted from gcc/testsuite/g++.dg/decorators/annotate-inject-neg.C by dg2lit.py
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fmetaclass -fsyntax-only -verify -verify-ignore-unexpected=note %s
// An on_finalize metafunction of a per-instantiation decorator may only change its own class: injecting into a namespace is an error (without -fdecorator-eager-instantiation); queue_injection (cls, ...) is an error, the class is complete once its work queue is done; injecting into another class, or into a class from a consteval block, is an error

#include <meta>

using namespace std::meta;

consteval void to_namespace_fin(info cls) {
  queue_injection(^^{ int injected_global; });  // expected-error {{a decorator that runs per instantiation may only change its own class}}
}
consteval std::meta::decorator_result to_namespace(std::meta::info) { return std::meta::on_finalize(^^to_namespace_fin); }
template <class T> @to_namespace struct A { T v; };
A<int> a;

consteval void member_fin(info cls) {
  queue_injection(cls, ^^{ int extra; });  // expected-error-re {{class {{.}}B<int>{{.}} is already complete: {{.}}queue_injection{{.}} after its work queue}}
}
consteval std::meta::decorator_result member(std::meta::info) { return std::meta::on_finalize(^^member_fin); }
template <class T> @member struct B { T v; };
B<int> b;

struct Other { };
consteval void other_fin(info cls) {
  queue_injection(^^Other, ^^{ friend void f(Other); });  // expected-error {{allowed only from a decorator of that class}}
}
consteval std::meta::decorator_result other(std::meta::info) { return std::meta::on_finalize(^^other_fin); }
@other struct C { };

consteval { queue_injection(^^Other, ^^{ friend void g(Other); }); }  // expected-error {{allowed only from a decorator of that class}}

// dg2lit: was { dg-prune-output "injects into the class" }
// dg2lit: was { dg-prune-output "in token sequence injected here" }
