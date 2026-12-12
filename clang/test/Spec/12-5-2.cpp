// recon/spec/behavior.md 12.5, example 2: a member's decorators run with the class; a member template's run when its specializations are formed.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify %s

#include <meta>
using namespace std::meta;

consteval decorator_result boom(info) { throw 1; }   // expected-note {{uncaught exception}}
template <class T> struct E {
  @boom static int s;                              // expected-error {{the call of the decorator is not a constant expression}} expected-note {{in call to 'boom(^^E<char>::s)'}}
  @boom template <class U> struct MT { };
};
E<char> e;                                         // expected-note {{in instantiation of template class 'E<char>' requested here}}
template <class T> struct F { @boom template <class U> struct MT { }; };
F<char> f;                                         // OK: no specialization of MT formed yet
template <> template <class U> struct F<char>::MT { };   // OK: boom never runs for F<char>::MT

F<char>::MT<int> never;
