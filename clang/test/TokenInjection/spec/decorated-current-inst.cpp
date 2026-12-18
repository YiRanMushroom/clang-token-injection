// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -fexperimental-macro-support -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

// Spec 3a.3 (P3294 2cfeb81): a class template whose own decorators or whose
// bases' on_derived hooks may add members counts as having members that are
// not known yet: this->m and S::m in its member bodies are looked up at the
// instantiation and find the added member, also when a non-dependent base has
// one of that name; an unqualified m follows the standard dependent-base
// lookup (and is warned about: hidden-by-added-member.cpp).
#include <meta>
using namespace std::meta;
consteval decorator_result addq(info) { return add_members(^^{ static constexpr int q() { return 2; } }); }
consteval decorator_result root(info) { return on_derived(^^addq); }
struct Base { static constexpr int q() { return 1; } };
@root struct R { };

template <class T> @addq struct T1 : Base {
  constexpr int viaThis() const { return this->q(); }
  constexpr int viaClass() const { return T1::q(); }
  constexpr int unqualified() const { return q(); } // expected-warning {{'q' refers to 'Base::q', not to the member 'q' that decorator 'addq' adds to 'T1<int>'}}
};
static_assert(T1<int>{}.viaThis() == 2 && T1<int>{}.viaClass() == 2 && T1<int>{}.unqualified() == 1);

template <class T> struct T2 : R, Base {
  constexpr int viaThis() const { return this->q(); }
  constexpr int unqualified() const { return q(); } // expected-warning {{'q' refers to 'Base::q', not to the member 'q' that an on_derived hook adds to 'T2<int>'}}
};
static_assert(T2<int>{}.viaThis() == 2 && T2<int>{}.unqualified() == 1);

// Only the decorator gives the member: without 'this->' the template would
// not find it.
template <class T> @addq struct T3 {
  constexpr int f() const { return this->q(); }
};
static_assert(T3<int>{}.f() == 2);

// Not a template: the members are added before the bodies are read.
struct N2 : R, Base {
  constexpr int viaThis() const { return this->q(); }
  constexpr int unqualified() const { return q(); }
};
static_assert(N2{}.viaThis() == 2 && N2{}.unqualified() == 2);
