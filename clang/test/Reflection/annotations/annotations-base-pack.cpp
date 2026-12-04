// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -fexperimental-new-constant-interpreter -fsyntax-only \
// RUN:   -Xclang -verify %s
// expected-no-diagnostics

// Ported from the GCC fork, g++.dg/reflect/annotations-base-pack.C
// (9b4d4d9cb32): an annotation pack expansion [[=N...]] on a base-specifier;
// each element becomes one annotation of the base at instantiation
// (R7-ANNOT-PACK, substCXX26Annotation).

#include <meta>

using namespace std::meta;

consteval info
base (info c, std::size_t i)
{
  return bases_of (c, access_context::unchecked ())[i];
}

struct B {}; struct P1 {}; struct P2 {};

template <int... N> struct D : [[=N...]] B {};
D<1, 2> d;
static_assert (annotations_of (base (^^D<1, 2>, 0)).size () == 2);
static_assert (extract<int> (annotations_of (base (^^D<1, 2>, 0))[0]) == 1);
static_assert (extract<int> (annotations_of (base (^^D<1, 2>, 0))[1]) == 2);

D<> e;
static_assert (annotations_of (base (^^D<>, 0)).size () == 0);

// Alongside a plain annotation, and on each base of a base pack expansion.
template <int... N> struct E : [[=0, =N...]] B {};
static_assert (annotations_of (base (^^E<7, 8, 9>, 0)).size () == 4);
static_assert (extract<int> (annotations_of (base (^^E<7, 8, 9>, 0))[3]) == 9);

template <class... Ts> struct F : [[=sizeof (Ts)...]] Ts... {};
static_assert (annotations_of (base (^^F<P1, P2>, 0)).size () == 2);
static_assert (annotations_of (base (^^F<P1, P2>, 1)).size () == 2);
