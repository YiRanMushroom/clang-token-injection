// Converted from gcc/testsuite/g++.dg/decorators/partial-spec-neg.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// Spec 12.5 (review [3.11], replacing the ban): a template that has
// decorators (before or after its template-head, on_instantiation hooks)
// may be partially specialized, and a partial specialization may be
// decorated.

#include <meta>

using namespace std::meta;

template <int N>
consteval decorator_result mark(info) { return keep(); }
template <int N>
consteval decorator_result hook(info) { return keep(); }
template <int N>
consteval decorator_result inst(info) { return on_instantiation(^^hook<N>); }

// Decorators after the template-head of the primary.
template <class T> @mark<1> struct A { T t; };
template <class T> struct A<T*> { };

// Decorators before the template-head of the primary, with a hook.
@inst<2> template <class T> struct B { T t; };
template <class T> struct B<T*> { };

// Only a decorator before the template-head.
@mark<3> template <class T> struct C { T t; };
template <class T> struct C<T*>;

// A partial specialization declared before the primary is decorated.
template <class T> struct D;
template <class T> struct D<T*> { };
@mark<4> template <class T> struct D { T t; };

// Decorators written on a partial specialization, after or before its
// template-head.
template <class T> struct E { T t; };
template <class T> @mark<5> struct E<T*> { };
@mark<6> template <class T> struct E<T&> { };

// Unaffected: partial and explicit specializations of a template without
// decorators (also one whose members are decorated), explicit
// specializations of a decorated template.
template <class T> struct F { T t; };
template <class T> struct F<T*> { int p; };
template <> struct F<char> { };
static_assert(sizeof(F<int*>) == sizeof(int));
template <class T> struct G { @mark<7> T t; };
template <class T> struct G<T*> { int p; };
static_assert(sizeof(G<int*>) == sizeof(int));
template <> struct A<char> { };
