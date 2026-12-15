// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify %s
//
// Spec 3a.2 (-fexperimental-macro-support): the member list of a class
// template is read at each instantiation, as template code with the
// arguments known: a macro call there that needs T is decided with them, once
// for each specialization. Member function bodies, default member
// initializers and the like are read when C++ instantiates them.
#include <meta>
using namespace std::meta;
using seq = token_sequence;

consteval seq int_impl(seq, seq) { return ^^{ int }; }
consteval seq long_impl(seq, seq) { return ^^{ long long }; }
consteval typ!(int) = int_impl;
consteval typ!(long) = long_impl;
consteval seq field_impl(seq, seq a) { return ^^{ int \(a) = 7; }; }
consteval field!(...) = field_impl;
consteval seq fail_impl(seq, seq) { throw "never expanded"; }
consteval fail!(...) = fail_impl;

// A member declaration whose type is chosen with T.
template <class T> struct Box {
  typ!(T{}) v;
  field!(count)
  constexpr T get() const { return T(v) + count; }
  // Never called: its macro never runs.
  int never() { return fail!(); }
  // Called: its macro runs when the member is instantiated.
  constexpr int sized() const { return sizeof(typ!(T{})); }
};
static_assert(std::is_same_v<decltype(Box<int>::v), int>);
static_assert(std::is_same_v<decltype(Box<long>::v), long long>);
static_assert(Box<int>{1}.get() == 8);
static_assert(Box<long>{2}.count == 7);
static_assert(Box<int>{}.sized() == 4 && Box<long>{}.sized() == 8);

// Members of the class read late see each other.
template <class T> struct Pair {
  field!(a)
  constexpr int sum() const { return a + b; }
  int b = typ!(T{})(3);
};
static_assert(Pair<int>{}.sum() == 10);

// Unqualified names do not find members of a dependent base (3a.1).
template <class T> struct Base { int base_v = 1; };
template <class T> struct Derived : Base<T> {
  field!(own)
  int ok() { return this->base_v + own; }
};
int use_derived() { return Derived<int>{}.ok(); }
template <class T> struct Derived2 : Base<T> {
  field!(own)
  int bad() { return base_v; } // expected-error {{use of undeclared identifier 'base_v'}}
};
int use_derived2() { return Derived2<int>{}.own; } // expected-note {{in instantiation of template class 'Derived2<int>' requested here}}
