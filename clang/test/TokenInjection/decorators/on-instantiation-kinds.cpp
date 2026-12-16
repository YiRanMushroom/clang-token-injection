// Spec 12.1 (DECO-5): on_instantiation from a decorator before the head
// works on every kind of template; it runs where and when a decorator after
// the head runs for that kind (12.2, 12.4), after those: on each function
// template specialization when first named after it was chosen, on each
// variable or alias template specialization when first formed. A template
// decorated before and after its head runs only those before it at its
// declaration (those after ran there once as well). Both modes.
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -fsyntax-only -Xclang -verify %s
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -fexperimental-macro-support -fsyntax-only -Xclang -verify %s
#include <meta>
#include <string>
using namespace std::meta;
consteval void note(info spec) {
  warning_at(^^{ x }[0], std::string("inst: ") + std::string(display_string_of(spec))); // #note
}
consteval decorator_result hooked(info) { return on_instantiation(^^note); }
consteval decorator_result after(info s) {
  warning_at(^^{ x }[0], std::string("after: ") + std::string(display_string_of(s))); // #after
  return keep();
}
// (display_string_of of a function or variable template specialization
// shows no arguments.)
// expected-warning@#note 2 {{inst: ft}}
// expected-warning@#note {{inst: vt}}
// expected-warning@#note {{inst: at<char>}}
// expected-warning@#note {{inst: both}}
// expected-warning@#after {{after: both}}
@hooked template <class T> T ft(T t) { return t; }
@hooked template <class T> constexpr T vt = T(1);
@hooked template <class T> using at = T*;
@hooked template <class T> @after T both(T t) { return t; }
int a = ft(1) + ft(1);
long b = ft<long>(2);
int c = vt<int>;
at<char> d = nullptr;
int e = both(3);
template <class T> struct C { };
consteval decorator_result bad(info) { return on_instantiation(^^note); }
@bad int notatemplate; // expected-error {{'on_instantiation' applies to a template}}
