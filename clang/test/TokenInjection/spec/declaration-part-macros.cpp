// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify %s
//
// Spec 3a.5 (-fexperimental-macro-support): in a part read at the definition
// nothing waits for the instantiation. A macro call there that needs the type
// of a template parameter is ill-formed, a decltype return type included; a
// macro whose positions are all '...' takes raw tokens and is fine. A block
// there that needs a template parameter is a hard error (3a.4).
#include <meta>
using namespace std::meta;
using seq = token_sequence;

consteval seq int_impl(seq, seq) { return ^^{ 1 }; }
consteval seq long_impl(seq, seq) { return ^^{ 2 }; }
consteval pick!(int) = int_impl;
consteval pick!(long) = long_impl;
consteval seq typ_impl(seq, seq a) { return a + ^^{ * }; }
consteval typ!(...) = typ_impl;

template <class T> decltype(pick!(T{})) g(T);           // expected-error {{call of expression macro 'pick!' cannot be expanded here: choosing the macro needs a type that depends on a template parameter}}
template <class T> void p1(T t, decltype(pick!(t)) y);  // expected-error {{call of expression macro 'pick!' cannot be expanded here: choosing the macro needs a type that depends on a template parameter}}
template <class T> requires (pick!(T{}) == 1) void p2(T); // expected-error {{call of expression macro 'pick!' cannot be expanded here: choosing the macro needs a type that depends on a template parameter}}
template <class T> concept C = pick!(T{}) == 1;         // expected-error {{call of expression macro 'pick!' cannot be expanded here: choosing the macro needs a type that depends on a template parameter}}
template <class T> decltype(pick!(T{})) vt = 0;         // expected-error {{call of expression macro 'pick!' cannot be expanded here: choosing the macro needs a type that depends on a template parameter}}
struct S {
  template <class T> decltype(pick!(T{})) m(T);         // expected-error {{call of expression macro 'pick!' cannot be expanded here: choosing the macro needs a type that depends on a template parameter}}
};

// Where a result needs T, the body computes it with a deduced return type.
template <class T> constexpr auto g2(T t) { return pick!(t); }
static_assert(g2(1L) == 2);

// Raw tokens are fine.
template <class T> typ!(T) f(T);
template <class T> using A = typ!(T);
static_assert(std::is_same_v<A<int>, int *>);

// A call that does not need T runs at the definition.
template <class T> decltype(pick!(1)) h(T);
static_assert(std::is_same_v<decltype(h(0)), int>);
