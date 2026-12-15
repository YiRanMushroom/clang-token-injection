// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify %s
//
// Spec 3a.2 (-fexperimental-macro-support): the member list of a partial
// specialization is read at each instantiation, as a class template's is.
// Member classes and local classes of templates are read with what encloses
// them, with the outer arguments known.
// expected-no-diagnostics
#include <meta>
using namespace std::meta;
using seq = token_sequence;

consteval seq int_impl(seq, seq) { return ^^{ int }; }
consteval seq long_impl(seq, seq) { return ^^{ long long }; }
consteval typ!(int) = int_impl;
consteval typ!(long) = long_impl;
consteval seq field_impl(seq, seq a) { return ^^{ int \(a) = 7; }; }
consteval field!(...) = field_impl;

// A partial specialization.
template <class T> struct P { static constexpr int which = 0; };
template <class T> struct P<T *> {
  typ!(T{}) v;
  field!(n)
  static constexpr int which = 1;
  constexpr int get() const { return int(v) + n; }
};
static_assert(P<char>::which == 0 && P<int *>::which == 1);
static_assert(std::is_same_v<decltype(P<long *>::v), long long>);
static_assert(P<int *>{2}.get() == 9);

// A member class: read with the enclosing member list.
template <class T> struct Outer {
  struct Inner {
    typ!(T{}) v;
    field!(m)
  };
  Inner in;
};
static_assert(std::is_same_v<decltype(Outer<long>::Inner::v), long long>);
static_assert(Outer<int>{}.in.m == 7);

// A local class of a function template: read with the body.
template <class T> constexpr int local() {
  struct L {
    typ!(T{}) v;
    field!(k)
  };
  return sizeof(L::v) + L{}.k;
}
static_assert(local<int>() == 4 + 7 && local<long>() == 8 + 7);
