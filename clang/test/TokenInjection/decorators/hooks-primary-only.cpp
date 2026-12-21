// Spec 12.5, 15.3: on_substitution and on_instantiation run only for
// specializations made from the primary template: not for explicit
// specializations of a class, function or variable template (named, or
// matched while being declared), nor for one made from a partial
// specialization, also when the hook is applied later with
// queue_meta_function. An on_instantiation attached later does not run for a
// specialization instantiated before. Both modes.
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -fsyntax-only -Xclang -verify %s
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -fexperimental-macro-support -fsyntax-only -Xclang -verify %s
#include <meta>
#include <string>
using namespace std::meta;
consteval void note(info spec) {
  warning_at(^^{ x }[0], std::string("subst: ") + std::string(display_string_of(spec))); // #subst
}
consteval void inst(info spec) {
  warning_at(^^{ x }[0], std::string("inst: ") + std::string(display_string_of(spec))); // #inst
}
consteval decorator_result hs(info) { return on_substitution(^^note); }
consteval decorator_result hi(info) { return on_instantiation(^^inst); }

@hs template <class T> struct Q { };
template <> struct Q<char> { };
template <class T> struct Q<T*> { };
Q<char> q1;
Q<int*> q2;
Q<int> q3;                       // expected-warning@#subst {{subst: Q<int>}}
@hs template <class T> constexpr int V = 1;
template <> constexpr int V<char> = 2;
int v = V<char>;
@hs template <class T> int F(T) { return 0; }
template <> int F<char>(char) { return 1; }
int f = F('c');
int g = F(1);                    // expected-warning@#subst {{subst: F}}

namespace third {
  template <class T> struct P { T v; };
  template <class T> struct P<T*> { int w; };
  template <> struct P<char> { };
}
third::P<long> early;            // instantiated before: no on_instantiation
third::P<long*> early2;
consteval { queue_meta_function(^^third::P, ^^hi); }
third::P<int> a;                 // expected-warning@#inst {{inst: third::P<int>}}
third::P<int*> b;
third::P<char> c;
