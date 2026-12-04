// Converted from gcc/testsuite/g++.dg/decorators/merge6-annotate-redefine.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -fdecorators -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// std::meta::annotate in a decorator (a decorator evaluation) annotates the
// real entity at once: a function, a class with a chain of decorators (the
// second sees the first's annotation and added member), a member function;
// a written annotation stays; an equal annotation is not added twice.
// (Formerly: annotations survive replacement, moot without redefine.)

#include <meta>

using namespace std::meta;

struct tag { int v; };

consteval int count(info r, int v) {
  int n = 0;
  for (info a : annotations_of_with_type(r, ^^tag))
    if (extract<tag>(a).v == v)
      ++n;
  return n;
}

consteval decorator_result tag1(info p) {
  annotate(p, reflect_constant(tag{1}));
  return keep();
}
@tag1 int f();
static_assert(count(^^f, 1) == 1);

// A chain on a class: the first decorator annotates and adds a member,
// the second sees both on the open class and annotates too; a written
// annotation.
consteval decorator_result t3(info p) {
  annotate(p, reflect_constant(tag{3}));
  return add_members(^^{ int a; });
}
consteval decorator_result t4(info p) {
  if (count(p, 3) != 1 || count(p, 5) != 1) throw "annotations not visible";
  if (nonstatic_data_members_of(p, access_context::unchecked()).size() != 1)
    throw "added member not visible";
  annotate(p, reflect_constant(tag{4}));
  return keep();
}
@t3 @t4 struct [[=tag{5}]] S { };
static_assert(count(^^S, 3) == 1 && count(^^S, 4) == 1 && count(^^S, 5) == 1);
static_assert(nonstatic_data_members_of(^^S, access_context::unchecked()).size() == 1);

// The declaration writes the annotation that annotate adds: not duplicated.
consteval decorator_result t6(info p) {
  annotate(p, reflect_constant(tag{6}));
  return keep();
}
@t6 [[=tag{6}]] int h();
static_assert(count(^^h, 6) == 1);

// A member function of a plain class.
struct C {
  @tag1 int f();
};
static_assert(count(^^C::f, 1) == 1);
