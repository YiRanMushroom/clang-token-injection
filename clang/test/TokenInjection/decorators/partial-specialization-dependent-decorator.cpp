// Spec 12.5 (O15; both modes): a decorator expression on a partial
// specialization that depends on its own template parameters is ill-formed,
// with an error naming the parameter, as in 2.6; one that does not runs once,
// at the declaration.
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -fsyntax-only -Xclang -verify %s
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -fexperimental-macro-support -fsyntax-only -Xclang -verify %s
#include <meta>
using namespace std::meta;
template <class T> consteval decorator_result d(info) { return keep(); }
consteval decorator_result e(info) {
  warning_at(^^{ x }[0], "e ran"); // #w
  return keep();
}
template <class T> struct P { };
template <class T> @d<T> struct P<T*> { };   // expected-error {{'d<T>' is not a constant expression}} expected-note {{'T' is a template parameter}}
template <class T> @e struct P<T&> { };
template <class T> @d<int> struct P<T[]> { };
P<int&> a;
P<long&> b;
P<int[]> c;
// expected-warning@#w 1 {{e ran}}
