// RUN: %clang_cc1 -std=c++26 -freflection -fsyntax-only -verify %s -fexperimental-new-constant-interpreter

// Annotations of base-specifiers (P3394, R7-BASE): Sema keeps them on the
// CXXBaseSpecifier (instantiated with the bases of a class template), and the
// native gather behind annotations_of / annotations_of_with_type (query 8)
// returns them for a reflection of a direct base class relationship (query 1).
// From the resource <meta> without a standard library. The facts hold with the
// GCC fork (bases_of + annotations_of).

#include <meta>

using std::meta::info;
using size_t = __SIZE_TYPE__;
constexpr unsigned Bases = 1, Annotations = 8;

consteval size_t gcount(info r, unsigned q, info ty) {
  return __builtin_meta_members_gather(nullptr, 0, r, q, ty, info{});
}
consteval info gnth(info r, unsigned q, size_t i, info ty) {
  size_t n = gcount(r, q, ty);
  info *p = new info[n];
  (void)__builtin_meta_members_gather(p, n, r, q, ty, info{});
  info x = p[i];
  delete[] p;
  return x;
}
// The i-th direct base (unchecked access context).
consteval info base(info c, size_t i) { return gnth(c, Bases, i, info{}); }
consteval size_t count(info r, info ty = info{}) {
  return gcount(r, Annotations, ty);
}
consteval info nth(info r, size_t i, info ty = info{}) {
  return gnth(r, Annotations, i, ty);
}
template <class T> consteval T value(info r, size_t i, info ty = info{}) {
  return std::meta::extract<T>(nth(r, i, ty));
}

struct Tag {
  int v;
};
struct B1 {};
struct B2 {};
struct B3 {};
struct P1 { char c; };
struct P4 { int i; };

// Several annotations per specifier and several specifiers, in source order;
// a base without annotations; access and virtual do not matter.
struct D : [[=1, =2]] B1, B2, [[=Tag{3}]] [[=4]] virtual public B3 {};
static_assert(count(base(^^D, 0)) == 2);
static_assert(value<int>(base(^^D, 0), 0) == 1);
static_assert(value<int>(base(^^D, 0), 1) == 2);
static_assert(count(base(^^D, 1)) == 0);
static_assert(count(base(^^D, 2)) == 2);
static_assert(value<Tag>(base(^^D, 2), 0).v == 3);
static_assert(value<int>(base(^^D, 2), 1) == 4);
static_assert(std::meta::is_annotation(nth(base(^^D, 0), 0)));
static_assert(std::meta::type_of(nth(base(^^D, 0), 0)) == ^^int);
static_assert(std::meta::constant_of(nth(base(^^D, 2), 0)) ==
              std::meta::reflect_constant(Tag{3}));
// annotations_of_with_type.
static_assert(count(base(^^D, 2), ^^int) == 1);
static_assert(value<int>(base(^^D, 2), 0, ^^int) == 4);
static_assert(count(base(^^D, 2), ^^const Tag) == 1);
static_assert(count(base(^^D, 0), ^^Tag) == 0);
// The annotations of a base are not those of the class.
static_assert(count(^^D) == 0);
struct [[=9]] E : [[=10]] B1 {};
static_assert(count(^^E) == 1 && value<int>(^^E, 0) == 9);
static_assert(count(base(^^E, 0)) == 1 && value<int>(base(^^E, 0), 0) == 10);

// Class templates: dependent and non-dependent annotations, dependent base
// types, and a pack expansion whose annotations use the pack.
template <int N, class... Ts> struct T : [[=N]] B1, [[=sizeof(Ts)]] Ts... {};
using TI = T<5, P1, P4>;
static_assert(count(base(^^TI, 0)) == 1 && value<int>(base(^^TI, 0), 0) == 5);
static_assert(value<size_t>(base(^^TI, 1), 0) == 1);
static_assert(value<size_t>(base(^^TI, 2), 0) == sizeof(P4));
template <class X> struct U : [[=7]] B1, [[=8]] X {};
static_assert(value<int>(base(^^U<B2>, 0), 0) == 7);
static_assert(value<int>(base(^^U<B2>, 1), 0) == 8);
static_assert(value<int>(base(^^U<B3>, 1), 0) == 8);

// Errors: the annotation is checked like any other; other attributes are
// still not supported on base-specifiers.
int nc; // #nc
// expected-note@#nc 2 {{declared here}}
struct F1 : [[=nc]] B1 {}; // expected-error {{C++26 annotation attribute requires an expression usable as a template argument}} \
                           // expected-note {{read of non-const variable 'nc'}}
struct F2 : [[deprecated]] B1 {}; // expected-error {{'deprecated' attribute cannot be applied to a base specifier}}
template <int N> struct F3 : [[=N == 1 ? nc : N]] B1 {}; // expected-error {{C++26 annotation attribute requires an expression usable as a template argument}} \
                                                          // expected-note {{read of non-const variable 'nc'}}
template <class... Ts> struct F4 : [[=sizeof(Ts)]] B1 {}; // expected-error {{contains unexpanded parameter pack 'Ts'}}
F3<1> f3; // expected-note {{in instantiation of template class 'F3<1>' requested here}}
F3<2> f3b;
static_assert(value<int>(base(^^F3<2>, 0), 0) == 2);
