// RUN: %clang_cc1 -std=c++26 -freflection -fsyntax-only -verify %s -fexperimental-new-constant-interpreter

// An annotation pack expansion [[=E...]] (P3394, R7-ANNOT-PACK) yields one
// annotation per element when the template is instantiated, on any
// declaration and on a base-specifier. The declaration facts hold with the GCC
// fork (g++.dg/reflect/annotation-identity.C); its base-specifier form ICEs
// there (handle_annotation_attribute).

#include <meta>

using std::meta::info;
using size_t = __SIZE_TYPE__;
constexpr unsigned Bases = 1, Annotations = 8;

consteval size_t gcount(info r, unsigned q) {
  return __builtin_meta_members_gather(nullptr, 0, r, q, info{}, info{});
}
consteval info gnth(info r, unsigned q, size_t i) {
  size_t n = gcount(r, q);
  info *p = new info[n];
  (void)__builtin_meta_members_gather(p, n, r, q, info{}, info{});
  info x = p[i];
  delete[] p;
  return x;
}
consteval size_t count(info r) { return gcount(r, Annotations); }
consteval info nth(info r, size_t i) { return gnth(r, Annotations, i); }
template <class T> consteval T value(info r, size_t i) {
  return std::meta::extract<T>(nth(r, i));
}

// GCC annotation-identity.C: each element is an annotation of its own.
template <int... N> struct [[=N...]] P {};
static_assert(nth(^^P<1, 1>, 0) != nth(^^P<1, 1>, 1));
constexpr info p1 = nth(^^P<1, 1>, 1);
static_assert(p1 == nth(^^P<1, 1>, 1));

static_assert(count(^^P<>) == 0);
static_assert(count(^^P<4, 5, 6>) == 3);
static_assert(value<int>(^^P<4, 5, 6>, 0) == 4);
static_assert(value<int>(^^P<4, 5, 6>, 2) == 6);

// Mixed with other annotations, in source order; a member; a function.
template <class... T> struct Q {
  [[=sizeof(T)..., =0]] int m;
};
static_assert(count(^^Q<char, short>::m) == 3);
static_assert(value<size_t>(^^Q<char, short>::m, 1) == 2);
static_assert(value<int>(^^Q<char, short>::m, 2) == 0);

template <int... N> void f [[=(N * 2)...]] ();
static_assert(count(^^f<3, 4>) == 2);
static_assert(value<int>(^^f<3, 4>, 1) == 8);

// A base-specifier.
struct B {};
template <int... N> struct D : [[=N...]] B {};
static_assert(count(gnth(^^D<7, 8>, Bases, 0)) == 2);
static_assert(value<int>(gnth(^^D<7, 8>, Bases, 0), 1) == 8);

struct [[=(1)...]] X {}; // expected-error {{does not contain any unexpanded parameter packs}}
