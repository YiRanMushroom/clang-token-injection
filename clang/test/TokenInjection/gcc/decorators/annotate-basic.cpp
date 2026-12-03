// Converted from gcc/testsuite/g++.dg/decorators/annotate-basic.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// std::meta::annotate: any entity may be annotated during an evaluation that may have effects (consteval block, decorator); later queries see it (a later consteval block, a later requires-clause); an equal annotation (same type and value, written in the source or added before) is not added again; annotations_of on a specialization of a class template with a per-instantiation void decorator completes it first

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

template <class T> constexpr int pick = 0;
template <class T> requires (count(^^T, 1) == 1) constexpr int pick<T> = 1;

// An unrelated class and a namespace, from a consteval block.
struct U { };
namespace N { }
consteval {
  annotate(^^U, reflect_constant(tag{1}));
  annotate(^^N, reflect_constant(tag{2}));
}
static_assert(count(^^U, 1) == 1 && count(^^N, 2) == 1);
static_assert(pick<U> == 1);

// From a decorator of another class.
struct V { };
consteval void mark_v_fin(info) { annotate(^^V, reflect_constant(tag{3})); }
consteval std::meta::decorator_result mark_v(std::meta::info) { return std::meta::on_finalize(^^mark_v_fin); }
@mark_v struct W { };
static_assert(count(^^V, 3) == 1);

// Equal annotations are not added again; written ones count; different
// values are separate; the order is the order of addition.
struct [[=tag{4}]] S { };
consteval {
  annotate(^^S, reflect_constant(tag{4}));
  annotate(^^S, reflect_constant(tag{4}));
}
static_assert(annotations_of(^^S).size() == 1);
consteval { annotate(^^S, reflect_constant(tag{5})); annotate(^^S, reflect_constant(tag{5})); }
static_assert(annotations_of(^^S).size() == 2);
static_assert(extract<tag>(annotations_of(^^S)[0]).v == 4);
static_assert(extract<tag>(annotations_of(^^S)[1]).v == 5);

// Visible later in the same evaluation.
struct X { };
consteval {
  annotate(^^X, reflect_constant(tag{7}));
  if (count(^^X, 7) != 1)
    throw "not seen";
}

// Variables and functions.
int var;
void fn();
consteval { annotate(^^var, reflect_constant(tag{8})); annotate(^^fn, reflect_constant(8)); }
static_assert(count(^^var, 8) == 1);
static_assert(annotations_of_with_type(^^fn, ^^int).size() == 1);

// Per-instantiation decorator: every specialization annotates itself and
// the same value onto N; N keeps one.
consteval void per_fin(info cls) {
  annotate(cls, reflect_constant(tag{9}));
  annotate(^^N, reflect_constant(tag{6}));
}
consteval std::meta::decorator_result per(std::meta::info) { return std::meta::on_finalize(^^per_fin); }
template <class T> @per struct Box { T v; };
Box<int> bi;
Box<long> bl;
static_assert(count(^^N, 6) == 1);
// Query-driven completion: Box<char> was never used before.
static_assert(count(^^Box<char>, 9) == 1);
static_assert(count(^^Box<short>, 9) == 1);
