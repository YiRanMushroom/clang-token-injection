// Converted from gcc/testsuite/g++.dg/token-injection/remove-annotation.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// std::meta::remove of a reflection of an annotation (from annotations_of) removes exactly that annotation from its entity, written in the source or added by annotate; on classes, variables, functions and non-static data members.  Only a decorator of the entity itself may remove its annotations (the rule for every change of a declaration): not a consteval block, not a decorator of another entity with a reflection kept in a constexpr variable.  (std::meta::deannotate was dropped: removing each matching annotation does the same.)

#include <meta>

using namespace std::meta;

struct tag { int v; };

consteval int value (info a) { return extract<tag> (a).v; }

// @rm<I>: removes the I-th annotation of the decorated entity.
template <int I>
consteval decorator_result rm (info e)
{
  remove (annotations_of (e)[I]);
  return keep ();
}

@rm<0> @rm<1> struct [[=tag{1}, =tag{2}, =tag{1}]] A { };
static_assert (annotations_of (^^A).size () == 1);
static_assert (value (annotations_of (^^A)[0]) == 2);

// Added by annotate.
consteval decorator_result add_two (info e)
{
  annotate (e, reflect_constant (tag{5}));
  annotate (e, reflect_constant (tag{6}));
  remove (annotations_of (e)[0]);
  return keep ();
}
@add_two struct U { };
static_assert (annotations_of (^^U).size () == 1);
static_assert (value (annotations_of (^^U)[0]) == 6);

// Scalars, equal values on one entity: one of them (a copy of a scalar
// annotation is matched by value; the first equal one goes).
consteval int threes (info r)
{
  int n = 0;
  for (info a : annotations_of (r))
    n += extract<int> (a) == 3;
  return n;
}
@rm<2> [[=3, =4, =3]] int var;
static_assert (annotations_of (^^var).size () == 2 && threes (^^var) == 1);
@rm<2> @rm<1> [[=13, =14, =13]] int var2;   // (values not used elsewhere)
static_assert (annotations_of (^^var2).size () == 1);

@rm<0> [[=tag{7}]] void fn ();
static_assert (annotations_of (^^fn).size () == 0);

struct M
{
  @rm<1> [[=tag{9}]] [[=tag{10}]] int m;
};
static_assert (annotations_of (^^M::m).size () == 1);
static_assert (value (annotations_of (^^M::m)[0]) == 9);

// Every annotation equal to a value (what deannotate did).
consteval decorator_result drop_ones (info e)
{
  for (info a : annotations_of (e))
    if (constant_of (a) == reflect_constant (tag{1}))
      remove (a);
  return keep ();
}
@drop_ones struct [[=tag{1}, =tag{1}, =tag{2}]] V { };
static_assert (annotations_of (^^V).size () == 1);
static_assert (value (annotations_of (^^V)[0]) == 2);

// A reflection kept in a constexpr variable, used by a decorator of another
// entity.
struct [[=tag{3}]] Kept0 { };	// expected-note {{'struct Kept0' declared here}}
constexpr info kept = annotations_of (^^Kept0)[0];
consteval decorator_result rm_kept (info)
{
  remove (kept);	// expected-error {{'remove' can change only the declaration being decorated; 'struct Kept0' is not it}}
  return keep ();
}
@rm_kept struct Other { };

// Not from a consteval block.
struct [[=tag{11}]] W { };	// expected-note {{'struct W' declared here}}
consteval { remove (annotations_of (^^W)[0]); }	// expected-error {{'remove' can change only the declaration being decorated; 'struct W' is not it}}
using Alias [[=tag{8}]] = int;	// expected-note {{declared here}}
consteval { remove (annotations_of (^^Alias)[0]); }	// expected-error {{'remove' can change only the declaration being decorated}}

// dg2lit: was { dg-prune-output "in 'constexpr' expansion" }
