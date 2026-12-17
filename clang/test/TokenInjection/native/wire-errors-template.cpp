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
constexpr int a1 = par(P{}); // expected-error {{the parameter type 'P' does not cross: std::meta::wire<P> is not defined}}
constexpr int a2 = par(Q{}); // expected-error {{the parameter type 'Q' does not cross: std::meta::wire<Q> is not defined}}

@native_consteval template <class X> consteval int vec(std::vector<X> x);
constexpr int b = vec(std::vector<P>{}); // expected-error {{the parameter type 'std::vector<P>' does not cross: std::meta::wire<std::vector<P>> is not defined}}

@native_consteval template <class X> consteval X ret(int);
constexpr bool c1 = ret<P>(1).p; // expected-error {{the return type 'P' does not cross: std::meta::wire<P> is not defined}}
constexpr bool c2 = ret<int *>(1); // expected-error {{the return type 'int *' is a pointer: a pointer cannot be returned}}

@native_consteval template <class X> consteval int ref(const X &x);
constexpr int d = ref(P{}); // expected-error {{the parameter type 'const P &' is a reference: it crosses only through std::meta::translate_wire<const P &>, which is not defined}}
