// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
//
// Spec 3a.2 (P3294 fb377b3, 668be8e): the constructor declarations written at
// the top level of a class template's member list are part of the template's
// declaration, read at the definition; implicit deduction guides come from
// them. A macro call in one that needs T is ill-formed (3a.5); one that fails
// for another reason (a member's name) gives no guide. A class whose member
// list is read late has no aggregate deduction.
#include <meta>
using namespace std::meta;
using seq = token_sequence;

consteval seq field_impl(seq, seq a) { return ^^{ int \(a) = 0; }; }
consteval field!(...) = field_impl;
consteval seq sz_impl(seq, seq) { return ^^{ int }; }
consteval sz!(int) = sz_impl;
consteval seq ctor_impl(seq, seq) { return ^^{ Hidden(int, int, int) {} }; }
consteval ctor!(...) = ctor_impl;

template <class T> struct Box {
  field!(count)
  Box(T) {}
  using value_type = T;
  Box(value_type, int) {}
};
Box b{1};
static_assert(std::is_same_v<decltype(b), Box<int>>);
Box c{1, 2}; // expected-error {{no viable constructor or deduction guide for deduction of template arguments of 'Box'}}

// A constructor template gives its guide.
template <class T> struct Ptr {
  field!(n)
  template <class U> Ptr(T, U *) {}
};
int i;
Ptr p{1L, &i};
static_assert(std::is_same_v<decltype(p), Ptr<long>>);

// Explicit and constexpr specifiers, after an access specifier.
template <class T> class Priv {
  field!(n)
public:
  explicit constexpr Priv(T, T) {}
};
Priv pr(1, 2);
static_assert(std::is_same_v<decltype(pr), Priv<int>>);

// A macro call that needs T in a constructor declaration.
template <class T> struct Bad {
  field!(n)
  Bad(decltype(sz!(T{}))) {} // expected-error {{call of expression macro 'sz!' cannot be expanded here: choosing the macro needs a type that depends on a template parameter}}
};

// A constructor that a macro adds gives no guide.
template <class T> struct Hidden {
  ctor!()
};
Hidden h{1, 2, 3}; // expected-error {{no viable constructor or deduction guide}}

// No aggregate deduction; a written guide works.
template <class T> struct Agg { field!(x) T v; };
Agg a{1}; // expected-error {{no viable constructor or deduction guide}}
template <class T> struct Agg2 { field!(x) T v; };
template <class T> Agg2(T) -> Agg2<T>;
Agg2 a2{0};
static_assert(std::is_same_v<decltype(a2), Agg2<int>>);
