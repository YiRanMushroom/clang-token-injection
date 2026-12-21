// recon/spec/behavior.md 4.4 (lookup "as if written there"): at a scope in
// a specialization made from a template, a template parameter's name means
// its argument, after the specialization's own members (a member of a
// non-dependent base hides it, [temp.local]); a partial specialization has
// its own parameters, an explicit specialization none; T::member goes on in
// the class T names. Native lookup is the same lookup (SemaNative::lookup).
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -fsyntax-only -Xclang -verify %s
// expected-no-diagnostics

#include <meta>
#include <array>
using namespace std::meta;

template <class> struct Box2 {};
template <class T, int N> struct C {};
C<int, 3> c3;
constexpr info c = ^^C<int, 3>;
static_assert(lookup(c, "T") == ^^int);
static_assert(lookup(c, "N") == reflect_constant(3));
static_assert(lookup(c, ^^{ T }) == ^^int);
// A type-id given whole.
static_assert(lookup(c, "Box2<T>") == ^^Box2<int>);
static_assert(lookup(c, "T *") == ^^int *);
static_assert(lookup(c, "std::array<T, N>") == ^^std::array<int, 3>);
static_assert(lookup(c, ^^{ Box2<T> }) == ^^Box2<int>);

// The scope of the template itself: a parameter's name means the parameter.
template <class T, int N> struct D {
  consteval {
    constexpr info s = access_context::current().scope();
    static_assert(lookup(s, "T") == ^^T);
  }
};

// A function template specialization.
template <class U> constexpr int f() { return 0; }
int fc = f<char>();
static_assert(lookup(^^f<char>, "U") == ^^char);

// A partial specialization: its own parameters.
template <class A, class B> struct Pr {};
template <class X> struct Pr<X *, int> {};
Pr<char *, int> pr;
static_assert(lookup(^^Pr<char *, int>, "X") == ^^char);
static_assert(lookup(^^Pr<char *, int>, "A") == info{});

// A member function template of a class template: both levels.
template <class T> struct Out {
  template <int K> static constexpr int g() { return K; }
};
int g7 = Out<long>::g<7>();
static_assert(lookup(^^Out<long>::g<7>, "T") == ^^long);
static_assert(lookup(^^Out<long>::g<7>, "K") == reflect_constant(7));

// A member of a non-dependent base hides the parameter ([temp.local]).
struct Base { using T = double; };
template <class T> struct Der : Base {};
Der<int> der;
static_assert(lookup(^^Der<int>, "T") == ^^Base::T);

// An explicit specialization has no parameters.
template <class T> struct E {};
template <> struct E<int> {
  consteval {
    static_assert(lookup(access_context::current().scope(), "T") == info{});
  }
};

// T::member through the argument.
struct Holder { using type = short; };
template <class T> struct Q {};
Q<Holder> q;
static_assert(lookup(^^Q<Holder>, "T::type") == ^^Holder::type);

// A template template parameter.
template <class> struct Box {};
template <template <class> class TT> struct W {};
W<Box> w;
static_assert(lookup(^^W<Box>, "TT") == ^^Box);
