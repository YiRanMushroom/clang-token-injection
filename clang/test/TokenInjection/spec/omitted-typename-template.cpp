// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -frelaxed-dependent-names -fsyntax-only -Xclang -verify %s
//
// Spec 3a.6 (-fexperimental-macro-support -frelaxed-dependent-names):
// 'typename' and 'template' may be left out before a dependent name in a part
// read at the instantiation. A body that leaves one out is read at each
// instantiation even when it has no macro or block. In a part read at the
// definition they are needed.
#include <meta>
using namespace std::meta;
using seq = token_sequence;

consteval seq one_impl(seq, seq) { return ^^{ 1 }; }
consteval one!(...) = one_impl;

struct A {
  using type = int;
  static constexpr int value = 3;
  template <int N> static constexpr int g() { return N; }
  template <int N> constexpr int get() const { return N + 10; }
};
struct B {
  static constexpr int type = 4;  // not a type
  int get = 7;                    // not a template
};

// A body read at each instantiation because it has a macro.
template <class T> constexpr int kept(T t) {
  T::type x = one!();          // typename T::type x
  T::type * p = &x;            // a declaration, not a multiplication
  return *p + t.get<0>() + T::g<5>() + T::value;
}
static_assert(kept(A{}) == 1 + 10 + 5 + 3);

// No macro: the body is read at each instantiation because it leaves one out.
template <class T> constexpr int omits_typename() {
  T::type x = 2;
  T::type & r = x;
  T::type * p = &r;
  return *p;
}
static_assert(omits_typename<A>() == 2);

template <class T> constexpr int omits_template(T t) {
  return t.get<1>() + T::g<6>();
}
static_assert(omits_template(A{}) == 11 + 6);

// What the name is depends on the specialization.
template <class T> constexpr int depends(T t) {
  return one!() + T::type * 2 + (t.get < 8);   // B: a value, and a comparison
}
static_assert(depends(B{}) == 1 + 8 + 1);

// In a generic lambda without a capture-default, as in a function template.
constexpr int in_lambda() {
  auto l = [](auto t) { decltype(t)::type x = 5; return x + t.get<2>(); };
  return l(A{});
}
static_assert(in_lambda() == 5 + 12);

// A template body that is never instantiated is not read.
template <class T> void never(T t) { T::type * p = t.nothing<1>(); }

// A body that writes the keywords is read at the definition, as before.
template <class T> constexpr int written(T t) {
  typename T::type x = 9;
  return x + t.template get<0>();
}
static_assert(written(A{}) == 19);

// Read at the definition: a parameter type needs 'template'.
template <class T> void sig(T t, decltype(t.get<0>()) x); // expected-error {{missing 'template' keyword prior to dependent template name 'get'}}
