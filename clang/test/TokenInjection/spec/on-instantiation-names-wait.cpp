// Spec 3a.3, 12.2, 15.3: a class template that gets an on_instantiation
// function, from a decorator before its head or from queue_meta_function in
// one of its blocks, gains members when it is instantiated, as with a
// decorator after the head: this->name and A::name in its member bodies are
// looked up in the specialization.
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -fsyntax-only -Xclang -verify %s
#include <meta>
using namespace std::meta;

consteval decorator_result per(info) { return add_members(^^{ public: static constexpr int q = 7; }); }
consteval decorator_result before(info) { return on_instantiation(^^per); }
struct Base { static constexpr int q = 1; };

@before template <class T> struct A : Base {
  constexpr int h() const { return this->q; }
  static constexpr int s() { return A::q; }
};
static_assert(A<int>{}.h() == 7 && A<int>::s() == 7);

template <class T> @per struct B : Base { constexpr int h() const { return this->q; } };
static_assert(B<int>{}.h() == 7);

// Without a base: the name is known only in the specialization.
@before template <class T> struct C { static constexpr int s() { return C::q; } };
static_assert(C<int>::s() == 7);

// Attached from a block of the template.
consteval decorator_result per_specialization(info) { return on_instantiation(^^per); }
template <class T> struct D : Base {
  consteval { queue_meta_function(access_context::current().scope(), ^^per_specialization); }
  static constexpr int s() { return D::q; }
};
static_assert(D<int>::s() == 7);

// A template that gains no members: the name is looked up at the definition.
template <class T> struct E { int h() { return this->q; } }; // expected-error {{no member named 'q' in 'E<T>'}}
