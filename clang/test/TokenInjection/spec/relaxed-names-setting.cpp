// Spec 3a.6: a template's parts are read with the -frelaxed-dependent-names
// setting of the translation unit that defines it, so a PCH built with the
// option works in a unit built without it. Without it, the keywords are
// needed, also in a body read at the instantiation.
//
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -frelaxed-dependent-names -triple x86_64-linux-gnu -emit-pch -o %t.pch %s
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -triple x86_64-linux-gnu -include-pch %t.pch -fsyntax-only -verify=pch %s
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -triple x86_64-linux-gnu -include %s -fsyntax-only -verify=strict -verify-ignore-unexpected=note %s
// pch-no-diagnostics

#ifndef HEADER_INCLUDED
#define HEADER_INCLUDED
using seq = std::meta::token_sequence;
consteval seq one_impl(seq, seq) { return ^^{ 1 }; }
consteval one!(...) = one_impl;
struct A {
  using type = int;
  template <int N> constexpr int get() const { return N + 10; }
};
template <class T> constexpr int kept(T t) {
  T::type * p = nullptr;   // strict-error {{use of undeclared identifier 'p'}}
  return one!() + t.get<0>() + (p ? 1 : 0);  // strict-error {{missing 'template' keyword prior to dependent template name 'get'}}
}
template <class T> constexpr int as_if(T t) {
  T::type x = 2;           // strict-error {{missing 'typename' prior to dependent type name 'T::type'}}
  return x + t.get<1>();   // strict-error {{missing 'template' keyword prior to dependent template name 'get'}}
}
#else
static_assert(kept(A{}) == 11);   // strict-error {{static assertion expression is not an integral constant expression}}
static_assert(as_if(A{}) == 13);  // strict-error {{static assertion expression is not an integral constant expression}}
#endif
