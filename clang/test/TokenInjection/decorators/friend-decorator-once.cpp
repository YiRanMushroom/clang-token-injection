// Spec 3a.8 (DECO-8; both modes): a decorator on a friend declaration of a
// class template that names an entity not depending on the template's
// parameters runs once, when the member list is first read; one on a friend
// that depends on them, or a decorator that depends on them, runs with each
// specialization.
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -fsyntax-only -Xclang -verify %s
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -fexperimental-macro-support -fsyntax-only -Xclang -verify %s
#include <meta>
using namespace std::meta;
consteval decorator_result same(info t) {
  warning_at(^^{ x }[0], std::string("ran on: ") + std::string(display_string_of(t))); // #w
  return keep();
}
template <class T> consteval decorator_result tag(info t) { return same(t); }
int indep(int);
struct FD;
template <class T> struct I {
  @same friend int indep(int);
  @same friend class FC;
  @same friend int dep(I) { return 0; }
  @tag<T> friend struct FD;
};
I<int> c;
I<char> d;
// expected-warning@#w 1 {{ran on: indep}}
// expected-warning@#w 1 {{ran on: FC}}
// expected-warning@#w 2 {{ran on: dep}}
// expected-warning@#w 2 {{ran on: FD}}
// expected-note@* 0+ {{}}
