// recon/spec/behavior.md 12.4, example 4: members, nested classes and local classes are decorated for each specialization they belong to.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify %s

// expected-no-diagnostics
#include <meta>
using namespace std::meta;

// d: annotates what it runs on with the reflection of that entity.
consteval decorator_result d(info e) { annotate(e, reflect_constant(e)); return keep(); }

consteval bool ran_on(info e) {
  return annotations_of(e).size() == 1 && extract<info>(annotations_of(e)[0]) == e;
}

template <class T> struct E {
  @d int m();                        // d runs on E<X>::m, for each E<X>
  @d struct In { };                  // d runs on E<X>::In, for each E<X>
};
template <class T> void g() {
  @d struct L { };                   // d runs on the local class of each g<X>
  static_assert(ran_on(^^L) && sizeof(T));
}

static_assert(ran_on(^^E<int>::m) && ran_on(^^E<char>::m));
static_assert(ran_on(^^E<int>::In) && ran_on(^^E<char>::In));
static_assert(^^E<int>::m != ^^E<char>::m && ^^E<int>::In != ^^E<char>::In);
template void g<int>();
template void g<char>();
