// Spec 12.2 (review R2 O13): a then() token decorator on a class template
// specialization whose template-head holds '>>' or a '>' in parentheses: the
// name is found at the template's own name location (a bracket scan of the
// head asserted). Both modes.
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -fsyntax-only -Xclang -verify %s
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -fexperimental-macro-support -fsyntax-only -Xclang -verify %s
// expected-no-diagnostics
#include <meta>
using namespace std::meta;
using seq = std::meta::token_sequence;
template <class> struct A {};
consteval decorator_result swap_body(seq d) {
  return replace(^^{ \(d.subseq(0, 2)) { long w; }; });
}
consteval decorator_result th(info) { return then(^^swap_body); }
template <class T, class U = A<A<T>>> @th struct Y { T v; };
Y<int> y;
long b = y.w;
template <class T, bool B = (2 > 1)> @th struct Z { T v; };
Z<int> z;
long c = z.w;
template <class T, class U = A<A<A<T>>>> @th struct X { T v; };
X<char> x;
long d = x.w;
