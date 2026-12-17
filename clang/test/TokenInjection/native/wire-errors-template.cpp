// recon/spec/behavior.md 4.2, 4.3 (FIX-NATIVE-WIRE-TEMPLATE-NOTES): a call of
// a specialization of a native_consteval function template whose types do
// not cross gets the error a function that is not a template gets, at the
// call, and nothing else: no static assertion or instantiation of
// std::meta::wire inside <meta>, no "no native code" error.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify %s
#include <meta>
#include <vector>
using namespace std::meta;

struct P { int *p; };
struct Q { int *q; };

@native_consteval template <class X> consteval int par(X x);
constexpr int a1 = par(P{}); // expected-error {{cannot pass argument of type 'P' to native function 'par'}} expected-note {{'std::meta::wire<P>' is an incomplete type}}
constexpr int a2 = par(Q{}); // expected-error {{cannot pass argument of type 'Q' to native function 'par'}} expected-note {{'std::meta::wire<Q>' is an incomplete type}}

@native_consteval template <class X> consteval int vec(std::vector<X> x);
constexpr int b = vec(std::vector<P>{}); // expected-error {{cannot pass argument of type 'std::vector<P>' to native function 'vec'}} expected-note {{'std::meta::wire<std::vector<P>>' is an incomplete type}}

@native_consteval template <class X> consteval X ret(int);
constexpr bool c1 = ret<P>(1).p; // expected-error {{cannot return value of type 'P' from native function 'ret'}} expected-note {{'std::meta::wire<P>' is an incomplete type}}
constexpr bool c2 = ret<int *>(1); // expected-error {{cannot return value of type 'int *' from native function 'ret'}} expected-note {{'int *' is a pointer type}}

@native_consteval template <class X> consteval int ref(const X &x);
constexpr int d = ref(P{}); // expected-error {{cannot pass argument of type 'const P &' to native function 'ref'}} expected-note {{'std::meta::translate_wire<const P &>' is an incomplete type}}
