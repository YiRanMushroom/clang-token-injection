// Converted from gcc/testsuite/g++.dg/decorators/open-entity-added-decorated.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -Xclang -fdecorators %s -o %t
// RUN: %t
// Decorators on the open entity: decorators written on members that
// add_members adds run when those members are parsed, exactly as for
// members written in the class (a member function's decorator before its
// body, on_class_completing joining the work queue of the class).

#include <meta>

using info = std::meta::info;
using namespace std::meta;

struct tag { int v; };

// Annotates the member it decorates.
consteval decorator_result mark(info m) {
  annotate(m, reflect_constant(tag{1}));
  return keep();
}

// Adds a static data member that counts the members of the class marked
// so far; runs in the work queue, after the decorators of the class.
consteval void count_marked(info c) { }
consteval decorator_result counter(info c) {
  int n = 0;
  for (info m : members_of(c, access_context::unchecked()))
    if (!annotations_of_with_type(m, ^^tag).empty())
      ++n;
  return add_members(^^{ static constexpr int marked = \(std::meta::reflect_constant(n)); });
}
consteval decorator_result count_later(info) {
  return on_class_completing(^^counter);
}

// The class decorator adds decorated members.
consteval decorator_result add_marked(info c) {
  return add_members(^^{
    @mark int a = 1;
    @mark static int f() { return 2; }
    @count_later int b = 3;
  });
}

@add_marked struct S { @mark int w = 0; };

static_assert(S::marked == 3);
static_assert(!annotations_of_with_type(^^S::a, ^^tag).empty());
static_assert(!annotations_of_with_type(^^S::f, ^^tag).empty());
static_assert(annotations_of_with_type(^^S::b, ^^tag).empty());

int main() {
  S s;
  return s.a + S::f() + s.b + s.w - 6;
}
