// Converted from gcc/testsuite/g++.dg/decorators/open-entity-function.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -Xclang -fdecorators %s -o %t
// RUN: %t
// Decorators on the open entity: a function's decorators run after its
// declarator, on the real function, before its body is parsed (the body
// sees what they did, e.g. an annotation); a variable's decorators run
// after its init-declarator; a member function's when its declaration has
// been parsed (its body waits for the class anyway).

#include <meta>

using info = std::meta::info;
using namespace std::meta;

struct tag { int v; };

consteval decorator_result tagged(info e) {
  annotate(e, reflect_constant(tag{7}));
  return keep();
}

consteval int tag_of(info e) {
  auto a = annotations_of_with_type(e, ^^tag);
  return a.empty() ? 0 : extract<tag>(constant_of(a[0])).v;
}

@tagged int f() {
  static_assert(tag_of(^^f) == 7);	// the decorator has run
  return tag_of(^^f);
}

int g();
@tagged int g() { return tag_of(^^g); }	// a definition after a declaration

@tagged int v = 1;
static_assert(tag_of(^^v) == 7);

struct S {
  @tagged int m() { return tag_of(^^S::m); }
  @tagged static int s;
};
static_assert(tag_of(^^S::m) == 7 && tag_of(^^S::s) == 7);

namespace ns { @tagged int h(int x) { return x + tag_of(^^h); } }

int main() {
  S s;
  return f() + g() + s.m() + ns::h(1) - 29;
}
