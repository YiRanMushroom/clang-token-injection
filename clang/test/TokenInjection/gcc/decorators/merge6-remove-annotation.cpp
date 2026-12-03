// Converted from gcc/testsuite/g++.dg/decorators/merge6-remove-annotation.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// std::meta::remove of an annotation in a decorator removes it from the
// real entity at once: written annotations, annotations added by an earlier
// decorator of the chain; a later decorator may add it again; on a class
// with add_members.  (Ported from std::meta::deannotate, which was dropped.)

#include <meta>

using namespace std::meta;

struct tag { int v; };

// What deannotate (e, v) did.
consteval void drop_value(info e, info v) {
  for (info a : annotations_of(e))
    if (type_of(a) == type_of(v) && constant_of(a) == v)
      remove(a);
}

consteval int count(info r, int v) {
  int n = 0;
  for (info a : annotations_of_with_type(r, ^^tag))
    if (extract<tag>(a).v == v)
      ++n;
  return n;
}

// A written annotation, deannotated by the decorator.
consteval decorator_result drop1(info p) {
  drop_value(p, reflect_constant(tag{1}));
  return keep();
}
[[=tag{1}, =tag{9}]] @drop1 int f();
static_assert(count(^^f, 1) == 0 && count(^^f, 9) == 1);

// Added by the first decorator, removed by the second.
consteval decorator_result add2(info p) {
  annotate(p, reflect_constant(tag{2}));
  return keep();
}
consteval decorator_result drop2(info p) {
  if (count(p, 2) != 1) throw "annotation not visible";
  drop_value(p, reflect_constant(tag{2}));
  return keep();
}
@add2 @drop2 int g();
static_assert(count(^^g, 2) == 0);

// A written annotation removed by the first decorator and added again by
// the second.
consteval decorator_result drop3(info p) {
  drop_value(p, reflect_constant(tag{3}));
  return keep();
}
consteval decorator_result add3(info p) {
  if (count(p, 3) != 0) throw "annotation not removed";
  annotate(p, reflect_constant(tag{3}));
  return keep();
}
[[=tag{3}]] @drop3 @add3 int h();
static_assert(count(^^h, 3) == 1);

// On a class, with add_members.
consteval decorator_result drop5(info p) {
  drop_value(p, reflect_constant(tag{5}));
  return add_members(^^{ int m; });
}
@drop5 struct [[=tag{5}, =tag{6}]] S { };
static_assert(count(^^S, 5) == 0 && count(^^S, 6) == 1);
static_assert(nonstatic_data_members_of(^^S, access_context::unchecked()).size() == 1);

// On a member function of a plain class.
struct C {
  [[=tag{7}, =tag{8}]] @drop1 @drop3 int m();
  [[=tag{1}, =tag{3}]] @drop1 @drop3 int n();
};
static_assert(count(^^C::m, 7) == 1 && count(^^C::m, 8) == 1);
static_assert(count(^^C::n, 1) == 0 && count(^^C::n, 3) == 0);
