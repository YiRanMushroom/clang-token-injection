// Converted from gcc/testsuite/g++.dg/decorators/member-template-neg.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// Decorators on members of class templates: a decorator must return std::meta::decorator_result, and add_members applies to a class definition, not to a member (also before the template-head of a member template, which runs on the member template when the class is instantiated); a decorator on a member runs per instantiation and its on_finalize may inject into a namespace

#include <meta>

using namespace std::meta;

// clang: not named replace, which with std::meta::replace would name
// decorators of both kinds (spec 7.1).
consteval token_sequence replace_fn(info) { return ^^{ void g(); }; }
consteval decorator_result adds(info) { return add_members(^^{ void g(); }); }
consteval void to_namespace_fin(info) {
  queue_injection(^^{ int injected_global; });
}
consteval std::meta::decorator_result to_namespace(std::meta::info) { return std::meta::on_finalize(^^to_namespace_fin); }

template <class T> struct A {
  @replace_fn void f();                    // expected-error {{a decorator must return 'std::meta::decorator_result'}}
  @adds template <class U> void h(U);   // expected-error {{'add_members' applies to the definition of a class}}
  @to_namespace void k();
};
A<int> a;
int use_injected_global = injected_global;
// Spec 12.5: the decorators before a member template's head run with A<int>, once.
void use_h() { a.h(1); }
