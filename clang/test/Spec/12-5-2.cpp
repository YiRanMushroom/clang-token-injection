// recon/spec/behavior.md 12.5, example 2: a member's decorators run with the class; a decorator before a member
// template's head runs on the member template then, one after the head on each of its specializations.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

#include <meta>
using namespace std::meta;

consteval decorator_result boom(info) { throw 1; }
template <class T> struct E {
  @boom static int s;                              // expected-error {{the call of the decorator is not a constant expression}}
  @boom template <class U> struct MT { };          // expected-error {{the call of the decorator is not a constant expression}}
};
E<char> e;                                         // error: boom runs on E<char>::s here (and on E<char>::MT)
template <class T> struct F { @boom template <class U> struct MT { }; };   // expected-error {{the call of the decorator is not a constant expression}}
F<char> f;                                         // error: boom runs on the template F<char>::MT here
template <class T> struct G { template <class U> @boom struct MT { }; };   // after the head
G<char> g;                                         // OK: no specialization of MT formed yet
template <> template <class U> struct G<char>::MT { };   // OK: boom never runs for G<char>::MT

// Added: a use of the explicit specialization, and a member variable template, before and after its head.
G<char>::MT<int> never;
template <class T> struct V { @boom template <class U> static constexpr int vt = 0; };   // expected-error {{the call of the decorator is not a constant expression}}
V<char> v;                                         // boom runs on the template V<char>::vt here
template <class T> struct W { template <class U> @boom static constexpr int vt = 0; };   // after the head
W<char> w;                                         // OK: no specialization of vt formed yet
