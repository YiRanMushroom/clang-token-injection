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
template <class T, int N> struct C {
  consteval {
    constexpr info s = access_context::current().scope();
    static_assert(s == ^^C<T, N>);
    static_assert(lookup(s, "T") == ^^T);
    static_assert(lookup(s, "N") == reflect_constant(N));
    static_assert(lookup(s, ^^{ T }) == ^^T);
    // A type-id given whole (FIX-LOOKUP-TEMPLATE-PARAMS-TYPE-ID).
    static_assert(lookup(s, "Box2<T>") == ^^Box2<T>);
    static_assert(lookup(s, "T *") == ^^T *);
    static_assert(lookup(s, "std::array<T, N>") == ^^std::array<T, N>);
    static_assert(lookup(s, ^^{ Box2<T> }) == ^^Box2<T>);
  }
};
C<int, 3> c;

template <class U> constexpr int f() {
  consteval {
    constexpr info s = access_context::current().scope();
    static_assert(lookup(s, "U") == ^^U);
  }
  return 0;
}
int x = f<char>();

static_assert(lookup(^^C<int, 3>, "T") == ^^int);

// A partial specialization: its own parameters.
template <class A, class B> struct Pr {};
template <class X> struct Pr<X *, int> {
  consteval {
    constexpr info s = access_context::current().scope();
    static_assert(lookup(s, "X") == ^^char);
    static_assert(lookup(s, "A") == info{});
  }
};
Pr<char *, int> pr;

// A member function template of a class template: both levels.
template <class T> struct Out {
  template <int K> static constexpr int g() {
    consteval {
      constexpr info s = access_context::current().scope();
      static_assert(lookup(s, "T") == ^^long);
      static_assert(lookup(s, "K") == reflect_constant(7));
    }
    return K;
  }
};
int g7 = Out<long>::g<7>();

// A member of a non-dependent base hides the parameter ([temp.local]).
struct Base { using T = double; };
template <class T> struct Der : Base {
  consteval {
    static_assert(lookup(access_context::current().scope(), "T") ==
                  ^^Base::T);
  }
};
Der<int> der;

// An explicit specialization has no parameters.
template <class T> struct E {};
template <> struct E<int> {
  consteval {
    static_assert(lookup(access_context::current().scope(), "T") == info{});
  }
};

// T::member through the argument.
struct Holder { using type = short; };
template <class T> struct Q {
  consteval {
    static_assert(lookup(access_context::current().scope(), "T::type") ==
                  ^^Holder::type);
  }
};
Q<Holder> q;

// A template template parameter.
template <class> struct Box {};
template <template <class> class TT> struct W {
  consteval {
    static_assert(lookup(access_context::current().scope(), "TT") == ^^Box);
  }
};
W<Box> w;
