// Converted from gcc/testsuite/g++.dg/token-injection/remove-annotation.C by dg2lit.py
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fsyntax-only -verify -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// std::meta::remove of a reflection of an annotation (from annotations_of) removes exactly that annotation from its entity, written in the source or added by annotate; also when the reflection was kept in a constexpr variable; on classes, variables, functions, non-static data members (also of a class being defined) and type aliases.  (std::meta::deannotate was dropped: removing each matching annotation does the same.)

#include <meta>

using namespace std::meta;

struct tag { int v; };

consteval int value (info a) { return extract<tag> (a).v; }

struct [[=tag{1}, =tag{2}, =tag{1}]] A { };
consteval { remove (annotations_of (^^A)[0]); }
static_assert (annotations_of (^^A).size () == 2);
static_assert (value (annotations_of (^^A)[0]) == 2);
static_assert (value (annotations_of (^^A)[1]) == 1);
constexpr info a1 = annotations_of (^^A)[1];
consteval { remove (a1); }
static_assert (annotations_of (^^A).size () == 1);
static_assert (value (annotations_of (^^A)[0]) == 2);

// Added by annotate.
struct U { };
consteval {
  annotate (^^U, reflect_constant (tag{5}));
  annotate (^^U, reflect_constant (tag{6}));
  remove (annotations_of (^^U)[0]);
}
static_assert (annotations_of (^^U).size () == 1);
static_assert (value (annotations_of (^^U)[0]) == 6);

// Scalars, equal values on one entity: one of them (a copy of a scalar
// annotation is matched by value; the first equal one goes).
[[=3, =4, =3]] int var;
consteval int threes (info r)
{
  int n = 0;
  for (info a : annotations_of (r))
    n += extract<int> (a) == 3;
  return n;
}
consteval { remove (annotations_of (^^var)[2]); }
static_assert (annotations_of (^^var).size () == 2 && threes (^^var) == 1);
consteval { remove (annotations_of (^^var)[1]); }
static_assert (annotations_of (^^var).size () == 1);

[[=tag{7}]] void fn ();
consteval { remove (annotations_of (^^fn)[0]); }
static_assert (annotations_of (^^fn).size () == 0);

using Alias [[=tag{8}]] = int;
consteval { remove (annotations_of (^^Alias)[0]); }
static_assert (annotations_of (^^Alias).size () == 0);

struct M
{
  [[=tag{9}]] [[=tag{10}]] int m;
  consteval { remove (annotations_of (^^M::m)[1]); }
  static_assert (annotations_of (^^M::m).size () == 1);
};
static_assert (value (annotations_of (^^M::m)[0]) == 9);

// Every annotation equal to a value (what deannotate did).
struct [[=tag{1}, =tag{1}, =tag{2}]] V { };
consteval {
  for (info a : annotations_of (^^V))
    if (constant_of (a) == reflect_constant (tag{1}))
      remove (a);
}
static_assert (annotations_of (^^V).size () == 1);
static_assert (value (annotations_of (^^V)[0]) == 2);
