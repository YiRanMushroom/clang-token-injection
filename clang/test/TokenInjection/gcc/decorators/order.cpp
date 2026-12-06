// Converted from gcc/testsuite/g++.dg/decorators/order.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass -Xclang -ftoken-reflections -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// Several decorators on one declaration run in the order written (user
// decision): `@a @b @c D' runs a, then b, then c, for every kind of
// decorated declaration, and the hooks they queue take effect in the same
// order (those of a before those of b, within one result the order of its
// chain).  Each decorator and hook records itself by annotating the log
// class of its case with its number.

#include <meta>

using namespace std::meta;

consteval void rec(info log, int n) { annotate(log, reflect_constant(n)); }

consteval bool order(info log, std::initializer_list<int> want) {
  auto a = annotations_of(log);
  if (a.size() != want.size())
    return false;
  int i = 0;
  for (int w : want)
    if (extract<int>(constant_of(a[i++])) != w)
      return false;
  return true;
}

// Records N.
template <info L, int N>
consteval decorator_result mark(info) {
  rec(L, N);
  return keep();
}

// Hooks: record N when they run.
template <info L, int N>
consteval void fin(info) { rec(L, N); }
template <info L, int N>
consteval decorator_result hook(info) {
  rec(L, N);
  return keep();
}

// A class at its closing brace.
struct L1 { };
@mark<^^L1, 1> @mark<^^L1, 2> @mark<^^L1, 3> struct C1 { int x; };
static_assert(order(^^L1, {1, 2, 3}));

// A function declaration and a function definition.
struct L2 { };
@mark<^^L2, 1> @mark<^^L2, 2> @mark<^^L2, 3> int f2();
@mark<^^L2, 4> @mark<^^L2, 5> @mark<^^L2, 6> int g2() { return 0; }
static_assert(order(^^L2, {1, 2, 3, 4, 5, 6}));

// A variable.
struct L3 { };
@mark<^^L3, 1> @mark<^^L3, 2> @mark<^^L3, 3> int v3 = 0;
static_assert(order(^^L3, {1, 2, 3}));

// Members: a data member, a member function, a nested class; then the
// class itself.
struct L4 { };
@mark<^^L4, 7> @mark<^^L4, 8> struct C4 {
  @mark<^^L4, 1> @mark<^^L4, 2> int x;
  @mark<^^L4, 3> @mark<^^L4, 4> void f() { }
  @mark<^^L4, 5> @mark<^^L4, 6> struct N { };
};
static_assert(order(^^L4, {1, 2, 3, 4, 5, 6, 7, 8}));

// Templates decorated before the template-head: a class template, a
// function template, a variable template.
struct L5 { };
@mark<^^L5, 1> @mark<^^L5, 2> template <class T> struct T5 { T t; };
@mark<^^L5, 3> @mark<^^L5, 4> template <class T> T f5(T t) { return t; }
@mark<^^L5, 5> @mark<^^L5, 6> template <class T> constexpr T v5 = T();
static_assert(order(^^L5, {1, 2, 3, 4, 5, 6}));

// Decorators after a template-head, run on each specialization: a class
// template, a function template, a member of a class template.
struct L6 { };
template <class T> @mark<^^L6, 1> @mark<^^L6, 2> struct T6 { T t; };
template <class T> @mark<^^L6, 3> @mark<^^L6, 4> int f6(T) { return 0; }
template <class T> struct M6 {
  @mark<^^L6, 5> @mark<^^L6, 6> T x;
};
static_assert(sizeof(T6<int>) == sizeof(int));
static_assert(order(^^L6, {1, 2}));
int i6 = f6(0);
static_assert(order(^^L6, {1, 2, 3, 4}));
static_assert(sizeof(M6<int>) == sizeof(int));
static_assert(order(^^L6, {1, 2, 3, 4, 5, 6}));

// Macros after @ (spec 13.3): an expansion takes the place of its macro.
struct L7 { };
@std::meta::macro consteval token_sequence two_three(token_sequence, token_sequence) {
  return ^^{ @mark<^^L7, 2> @mark<^^L7, 3> };
}
@mark<^^L7, 1> @two_three @mark<^^L7, 4> int f7();
static_assert(order(^^L7, {1, 2, 3, 4}));
struct L7b { };
@std::meta::macro consteval token_sequence nested_b(token_sequence, token_sequence) {
  return ^^{ @mark<^^L7b, 2> @mark<^^L7b, 3> };
}
@std::meta::macro consteval token_sequence outer_b(token_sequence, token_sequence) {
  return ^^{ @mark<^^L7b, 1> @nested_b @mark<^^L7b, 4> };
}
@outer_b @mark<^^L7b, 5> int g7();
static_assert(order(^^L7b, {1, 2, 3, 4, 5}));

// Hooks of a class: on_finalize, on_class_completing and on_definition,
// in the order of the decorators that queued them, within one result in
// the order of its chain (with_next).
struct L8 { };
template <int N>
consteval decorator_result hooks8(info) {
  rec(^^L8, N);
  return on_finalize(^^fin<^^L8, N + 100>)
    .with_next(on_class_completing(^^hook<^^L8, N + 10>))
    .with_next(on_definition(^^fin<^^L8, N + 200>))
    .with_next(on_finalize(^^fin<^^L8, N + 300>));
}
@hooks8<1> @hooks8<2> @hooks8<3> struct C8 { };
static_assert(order(^^L8, {1, 2, 3, 11, 12, 13,
			   101, 201, 301, 102, 202, 302, 103, 203, 303}));

// Hooks of a function definition and a variable: on_finalize and
// on_definition.
struct L9 { };
template <int N>
consteval decorator_result hooks9(info) {
  rec(^^L9, N);
  return on_definition(^^fin<^^L9, N + 200>)
    .with_next(on_finalize(^^fin<^^L9, N + 100>));
}
@hooks9<1> @hooks9<2> int f9() { return 0; }
static_assert(order(^^L9, {1, 2, 201, 101, 202, 102}));
struct L9b { };
template <int N>
consteval decorator_result hooks9b(info) {
  rec(^^L9b, N);
  return on_finalize(^^fin<^^L9b, N + 100>);
}
@hooks9b<1> @hooks9b<2> @hooks9b<3> int v9 = 1;
static_assert(order(^^L9b, {1, 2, 3, 101, 102, 103}));

// on_derived: attached in the order of the base's decorators, run in that
// order on a derived class (in its work queue).
struct L10 { };
template <int N>
consteval decorator_result derived10(info) {
  return on_derived(^^hook<^^L10, N>);
}
@derived10<1> @derived10<2> @derived10<3> struct B10 { };
@mark<^^L10, 0> struct D10 : B10 { };
static_assert(order(^^L10, {0, 1, 2, 3}));

// on_instantiation: attached in the order of the template's decorators,
// run in that order on each specialization.
struct L11 { };
template <int N>
consteval decorator_result inst11(info) {
  return on_instantiation(^^hook<^^L11, N>);
}
@inst11<1> @inst11<2> @inst11<3> template <class T> struct T11 { T t; };
static_assert(sizeof(T11<int>) == sizeof(int));
static_assert(order(^^L11, {1, 2, 3}));

// replace: in `@a @b @c D' with b replacing D by D', a has run on D (its
// hooks go to D'), then the decorators written on D' run, then c on D'.
struct L12 { };
template <int N>
consteval decorator_result hooks12(info) {
  rec(^^L12, N);
  return on_finalize(^^fin<^^L12, N + 100>);
}
consteval decorator_result rep12(info) {
  return replace(^^{ @hooks12<2> @hooks12<3> struct C12 { int y; }; });
}
@hooks12<1> @rep12 @hooks12<4> struct C12 { int x; };
static_assert(order(^^L12, {1, 2, 3, 4, 101, 102, 103, 104}));
static_assert(nonstatic_data_members_of(^^C12, access_context::unchecked())
	      .size() == 1);
static_assert(identifier_of(nonstatic_data_members_of
			    (^^C12, access_context::unchecked())[0]) == "y");

// A namespace (run after its definition), a reopened namespace, a
// namespace alias.
struct L13 { };
@mark<^^L13, 1> @mark<^^L13, 2> @mark<^^L13, 3> namespace N13 { }
@mark<^^L13, 4> @mark<^^L13, 5> namespace N13 { }
@mark<^^L13, 6> @mark<^^L13, 7> namespace A13 = N13;
static_assert(order(^^L13, {1, 2, 3, 4, 5, 6, 7}));
