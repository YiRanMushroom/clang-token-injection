// RUN: %clang_cc1 -std=c++26 -freflection -fsyntax-only -verify %s -fexperimental-new-constant-interpreter

// Annotations (P3394, R7): is_annotation, the native gather behind
// annotations_of and annotations_of_with_type (query 8,
// clang::meta::MemberQuery::Annotations; the scope argument is the type), and
// type_of, constant_of and extract of an annotation, from the resource <meta>
// without a standard library.

#include <meta>

using std::meta::info;
using size_t = __SIZE_TYPE__;
constexpr unsigned Annotations = 8;

// The two calls <meta> makes: the count, then the reflections.
consteval size_t count(info r, info ty = info{}) {
  return __builtin_meta_members_gather(nullptr, 0, r, Annotations, ty, info{});
}
consteval info nth(info r, size_t i, info ty = info{}) {
  size_t n = count(r, ty);
  info *p = new info[n];
  (void)__builtin_meta_members_gather(p, n, r, Annotations, ty, info{});
  info x = p[i];
  delete[] p;
  return x;
}
template <class T> consteval T value(info r, size_t i, info ty = info{}) {
  return std::meta::extract<T>(nth(r, i, ty));
}

struct Tag {
  int v;
};

// A class: several annotations per specifier and several specifiers, in
// source order.
struct [[=1, =2]] [[=Tag{3}]] S {
  [[=4]] int m;
  [[=5]] static int sm;
  [[=6]] void f();
};
static_assert(count(^^S) == 3);
static_assert(std::meta::is_annotation(nth(^^S, 0)));
static_assert(!std::meta::is_annotation(^^S));
static_assert(!std::meta::is_annotation(std::meta::reflect_constant(1)));
static_assert(value<int>(^^S, 0) == 1);
static_assert(value<int>(^^S, 1) == 2);
static_assert(value<Tag>(^^S, 2).v == 3);
static_assert(std::meta::type_of(nth(^^S, 0)) == ^^int);
static_assert(std::meta::remove_const(std::meta::type_of(nth(^^S, 2))) ==
              ^^Tag);
static_assert(std::meta::constant_of(nth(^^S, 0)) ==
              std::meta::reflect_constant(1));
static_assert(std::meta::constant_of(nth(^^S, 2)) ==
              std::meta::reflect_constant(Tag{3}));
// Members.
static_assert(count(^^S::m) == 1 && value<int>(^^S::m, 0) == 4);
static_assert(count(^^S::sm) == 1 && value<int>(^^S::sm, 0) == 5);
static_assert(count(^^S::f) == 1 && value<int>(^^S::f, 0) == 6);
// An alias of the class has the annotations of the alias declaration.
using SA = S;
static_assert(count(^^SA) == 0);

// Every annotation is a distinct entity, even with equal values.
struct [[=1, =1]] Twice {};
static_assert(nth(^^Twice, 0) != nth(^^Twice, 1));
static_assert(nth(^^Twice, 0) == nth(^^Twice, 0));

// Redeclarations: the annotations of each declaration, the first declaration
// first; a redeclaration without annotations adds none (inherited copies are
// not listed).
[[=1]] void r();
[[=2, =3]] void r();
void r();
void r [[=4]] ();
static_assert(count(^^r) == 4);
static_assert(value<int>(^^r, 0) == 1);
static_assert(value<int>(^^r, 1) == 2);
static_assert(value<int>(^^r, 2) == 3);
static_assert(value<int>(^^r, 3) == 4);

struct [[=1]] Fwd;
struct [[=2]] Fwd {};
static_assert(count(^^Fwd) == 2 && value<int>(^^Fwd, 1) == 2);

// Variables, enumerators, namespaces, type aliases.
[[=10]] int v;
enum E { e1 [[=11]], e2 };
namespace [[=12]] N {}
namespace [[=13]] N {}
using A [[=14]] = int;
static_assert(count(^^v) == 1 && value<int>(^^v, 0) == 10);
static_assert(count(^^e1) == 1 && value<int>(^^e1, 0) == 11);
static_assert(count(^^e2) == 0);
static_assert(count(^^N) == 2 && value<int>(^^N, 0) == 12 &&
              value<int>(^^N, 1) == 13);
static_assert(count(^^A) == 1 && value<int>(^^A, 0) == 14);
static_assert(count(^^int) == 0);
static_assert(count(^^::) == 0);

// annotations_of_with_type: cv ignored.
struct [[=1, =Tag{2}, =3L, =4]] W {};
static_assert(count(^^W, ^^int) == 2);
static_assert(count(^^W, ^^const int) == 2);
static_assert(count(^^W, ^^Tag) == 1);
static_assert(count(^^W, ^^long) == 1);
static_assert(count(^^W, ^^char) == 0);
static_assert(value<int>(^^W, 1, ^^int) == 4);
static_assert(value<long>(^^W, 0, ^^long) == 3);

// Templates: annotations are instantiated with the specialization.
template <class T> struct [[=sizeof(T)]] TS {};
static_assert(count(^^TS<int>) == 1 && value<size_t>(^^TS<int>, 0) == sizeof(int));
static_assert(value<size_t>(^^TS<double>, 0) == sizeof(double));
template <int N> [[=N, =N + 1]] void tf();
static_assert(count(^^tf<3>) == 2 && value<int>(^^tf<3>, 1) == 4);

// A function parameter: its declaration in each declaration of the function
// (parameters_of is query 7 of the gather).
void pf([[=7]] int);
void pf(int);
void pf([[=8]] int q);
consteval info param0(info f) {
  info *p = new info[1];
  (void)__builtin_meta_members_gather(p, 1, f, 7, info{}, info{});
  info x = p[0];
  delete[] p;
  return x;
}
static_assert(count(param0(^^pf)) == 2);
static_assert(value<int>(param0(^^pf), 0) == 7);
static_assert(value<int>(param0(^^pf), 1) == 8);

// Errors (the builtin called directly: no call notes).
struct Inc;
#define GATHER(r, ty) __builtin_meta_members_gather(nullptr, 0, r, Annotations, ty, info{})
static_assert(GATHER(^^TS, info{})); // expected-error {{not an integral constant expression}}   // expected-note {{expected a reflection of a type, type alias, variable, function, function parameter, namespace, enumerator, direct base class relationship, or non-static data member, but got}}
static_assert(GATHER(nth(^^S, 0), info{})); // expected-error {{not an integral constant expression}}   // expected-note {{expected a reflection of a type, type alias, variable, function, function parameter, namespace, enumerator, direct base class relationship, or non-static data member, but got}}
static_assert(GATHER(^^S, ^^Inc)); // expected-error {{not an integral constant expression}}   // expected-note {{expected a reflection of a complete type}}
static_assert(GATHER(^^S, ^^v)); // expected-error {{not an integral constant expression}}   // expected-note {{expected a reflection of a type or type alias}}
