// Converted from gcc/testsuite/g++.dg/decorators/annotations-survive.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -fdecorators -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// Annotations on the open entity (open-entity design; "annotations survive
// replacement" is moot without prototypes): a decorator sees the
// annotations written on the declaration, what it adds with annotate is on
// the entity itself, add_members does not repeat or drop them, and an
// equal annotation is not added twice.

#include <meta>

using namespace std::meta;

struct A { int v; };
struct B { int v; };

consteval std::size_t count(info r) { return annotations_of(r).size(); }

// The decorator sees the written annotation.
consteval decorator_result sees_one(info p) {
  if (count(p) != 1 || extract<A>(annotations_of(p)[0]).v != 1)
    throw "the written annotation is not visible";
  return keep();
}
[[=A{1}]] @sees_one int f();
static_assert(count(^^f) == 1);

// The same annotation again: not duplicated.
consteval decorator_result again(info p) {
  annotate(p, reflect_constant(A{2}));
  return keep();
}
[[=A{2}]] @again int g();
static_assert(count(^^g) == 1);

// Another annotation: both; the next decorator sees it.
consteval decorator_result add_b(info p) {
  annotate(p, reflect_constant(B{3}));
  return keep();
}
consteval decorator_result sees_two(info p) {
  if (count(p) != 2) throw "annotate is not visible to the next decorator";
  return keep();
}
@add_b @sees_two [[=A{4}]] int h();
static_assert(count(^^h) == 2);

// On a class, with members added.
consteval decorator_result members(info) { return add_members(^^{ int m; }); }
consteval decorator_result annotate_b(info p) {
  annotate(p, reflect_constant(B{5}));
  return keep();
}
@annotate_b @members struct [[=A{5}]] S { };
static_assert(count(^^S) == 2);
static_assert(nonstatic_data_members_of(^^S, access_context::unchecked()).size() == 1);
