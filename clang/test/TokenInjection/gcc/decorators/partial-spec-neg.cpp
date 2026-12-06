// Converted from gcc/testsuite/g++.dg/decorators/partial-spec-neg.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// Spec 12.5: a template that has decorators (before or after its
// template-head, on_instantiation hooks) cannot be partially specialized,
// and a partial specialization cannot be decorated.  Templates without
// decorators are unaffected.

#include <meta>

using namespace std::meta;

template <int N>
consteval decorator_result mark(info) { return keep(); }
template <int N>
consteval decorator_result hook(info) { return keep(); }
template <int N>
consteval decorator_result inst(info) { return on_instantiation(^^hook<N>); }

// Decorators after the template-head of the primary.
template <class T> @mark<1> struct A { T t; };	// expected-note {{decorated}}
template <class T> struct A<T*> { };		// expected-error {{a template that has decorators cannot be partially specialized}}

// Decorators before the template-head of the primary, with a hook.
@inst<2> template <class T> struct B { T t; };	// expected-note {{decorated}}
template <class T> struct B<T*> { };		// expected-error {{a template that has decorators cannot be partially specialized}}

// Only a decorator before the template-head.
@mark<3> template <class T> struct C { T t; };	// expected-note {{decorated}}
template <class T> struct C<T*>;		// expected-error {{a template that has decorators cannot be partially specialized}}

// A partial specialization declared before the primary is decorated: the
// error is at the partial specialization.
template <class T> struct D;
template <class T> struct D<T*> { };		// expected-error {{a template that has decorators cannot be partially specialized}}
@mark<4> template <class T> struct D { T t; };	// expected-note {{decorated}}

// Decorators written on a partial specialization, after or before its
// template-head.
template <class T> struct E { T t; };
template <class T> @mark<5> struct E<T*> { };	// expected-error {{a partial specialization cannot be decorated}}
@mark<6> template <class T> struct E<T&> { };	// expected-error {{a partial specialization cannot be decorated}}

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
