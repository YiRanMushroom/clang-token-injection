// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify %s
//
// Spec 3a.2 (-fexperimental-macro-support): an out-of-class definition of a
// member of a class template whose member list is read late is read with it,
// for each specialization, with the class as read; its body is read when the
// member is instantiated. Inside the member list, C<T>:: names the class as
// read too.
#include <meta>
using namespace std::meta;
using seq = token_sequence;

consteval seq int_impl(seq, seq) { return ^^{ int }; }
consteval seq long_impl(seq, seq) { return ^^{ long long }; }
consteval typ!(int) = int_impl;
consteval typ!(long) = long_impl;
consteval seq field_impl(seq, seq a) { return ^^{ int \(a) = 7; }; }
consteval field!(...) = field_impl;
consteval seq ten_impl(seq, seq) { return ^^{ 10 }; }
consteval ten!(...) = ten_impl;

template <class T> struct C {
  typ!(T{}) v;
  field!(n)
  constexpr int get() const;
  constexpr int twice() const;
  static constexpr int sz = sizeof(C<T>::v); // C<T>:: names the class as read
  using value_type = typ!(T{});
  constexpr value_type value() const;
};
// A body without macros.
template <class T> constexpr int C<T>::get() const { return int(v) + n; }
// A body with a macro: read when the member is instantiated.
template <class T> constexpr int C<T>::twice() const { return 2 * get() + ten!(); }
// A member type in the declarator.
template <class T> constexpr typename C<T>::value_type C<T>::value() const { return v; }

static_assert(C<int>{1}.get() == 8 && C<long>{2}.get() == 9);
static_assert(C<int>{1}.twice() == 26);
static_assert(C<int>::sz == 4 && C<long>::sz == 8);
static_assert(std::is_same_v<decltype(C<long>{}.value()), long long>);

// A definition seen after a specialization was read.
template <class T> struct D {
  field!(n)
  constexpr int late() const;
};
constexpr int early = sizeof(D<int>);
template <class T> constexpr int D<T>::late() const { return n + 1; }
static_assert(D<int>{}.late() == 8 && D<long>{}.late() == 8);

// No such member.
template <class T> struct E { field!(n) }; // expected-note {{E defined here}}
template <class T> void E<T>::nope() {} // expected-error {{out-of-line definition of 'nope' does not match any declaration in 'E<T>'}}
E<int> e; // expected-note {{in instantiation of template class 'E<int>' requested here}}
