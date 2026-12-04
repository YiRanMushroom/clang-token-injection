// Converted from gcc/testsuite/g++.dg/decorators/remove-annotation-value.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// Removing every annotation equal to a value (same type and value), written
// in the source or added by annotate, with std::meta::remove on the
// annotations from annotations_of, by the entity's own decorator (only it
// may change the entity); a value that is not there is a no-op;
// annotate (e, v, true) adds an equal annotation again and drop then
// removes all of them.  Equal annotations on several entities: each
// decorator removes those of its own entity only.  (Namespaces and
// enumerators cannot be decorated.)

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

// What deannotate (e, v) did.
consteval void drop_value(info e, info v) {
  for (info a : annotations_of(e))
    if (type_of(a) == type_of(v) && constant_of(a) == v)
      remove(a);
}

// @drop(v): a decorator that removes the annotations equal to v.
struct dropper {
  info v;
  consteval decorator_result operator()(info e) const {
    drop_value(e, v);
    return keep();
  }
};
consteval dropper drop(info v) { return {v}; }
struct adder {
  info v;
  bool dup;
  consteval decorator_result operator()(info e) const {
    annotate(e, v, dup);
    return keep();
  }
};
consteval adder add(info v, bool dup = false) { return {v, dup}; }

// Written in the source; values not there (another value, another type)
// change nothing.
@drop(reflect_constant(3)) @drop(reflect_constant(3L)) @drop(reflect_constant(tag{7}))
@drop(reflect_constant(tag{1}))
struct [[=tag{1}, =tag{2}, =3]] S { };
static_assert(annotations_of(^^S).size() == 1);
static_assert(count(^^S, 1) == 0 && count(^^S, 2) == 1);

// Added by annotate (decorators apply in the order written); the others
// keep their order.
@add(reflect_constant(tag{5})) @add(reflect_constant(tag{6})) @add(reflect_constant(tag{7}))
@drop(reflect_constant(tag{6}))
struct U { };
static_assert(annotations_of(^^U).size() == 2);
static_assert(extract<tag>(annotations_of(^^U)[0]).v == 5);
static_assert(extract<tag>(annotations_of(^^U)[1]).v == 7);

// allow_duplicates: added twice; drop removes all equal ones.
@add(reflect_constant(tag{1}), true) @add(reflect_constant(tag{1}), true)
@drop(reflect_constant(tag{1}))
struct D { };
static_assert(annotations_of(^^D).size() == 0);
// A written annotation and an added duplicate of it.
@add(reflect_constant(tag{4}), true) @drop(reflect_constant(tag{4}))
struct [[=tag{4}]] D2 { };
static_assert(count(^^D2, 4) == 0);

// Variables, functions, data members.
@drop(reflect_constant(1)) [[=1]] int var;
@drop(reflect_constant(1)) [[=1]] void fn();
struct M { @drop(reflect_constant(1)) [[=1]] int m; [[=1]] int k; };
static_assert(annotations_of(^^var).empty());
static_assert(annotations_of(^^fn).empty());
static_assert(annotations_of(^^M::m).empty());
static_assert(annotations_of(^^M::k).size() == 1);

// Equal annotations on several entities: only the entity's own go.
[[=2]] int w1;
@drop(reflect_constant(2)) [[=2]] int w2;
[[=tag{4}]] int w3;
@drop(reflect_constant(tag{4})) [[=tag{4}]] int w4;
static_assert(annotations_of(^^w1).size() == 1 && annotations_of(^^w2).empty());
static_assert(annotations_of(^^w3).size() == 1 && annotations_of(^^w4).empty());

// Per-instantiation decorator: each specialization strips what the
// template wrote.
// clang: per-specialization decorators are T4-SPEC; until then the decorator
// is refused and the annotations stay.
template <class T> @drop(reflect_constant(tag{9})) struct [[=tag{9}, =tag{8}]] Box { T v; }; // expected-error {{after a template-head or in a templated entity are not implemented yet}}
static_assert(count(^^Box<int>, 9) == 0 && count(^^Box<int>, 8) == 1); // expected-error {{static assertion failed}}
static_assert(count(^^Box<long>, 9) == 0); // expected-error {{static assertion failed}}

// A written scalar annotation is equal to the same value added by annotate.
@add(reflect_constant(3)) struct [[=3]] S3 { };
static_assert(annotations_of(^^S3).size() == 1);
