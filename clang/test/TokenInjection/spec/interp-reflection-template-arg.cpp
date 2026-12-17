// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify %s
//
// Spec 1.3: an interpolated reflection \(r) needs no parentheses as a
// template argument: its kind is known when it is inserted, so
// A<\(reflect_constant(3))> is A<3> and A<\(^^int)> is A<int>. A written
// [: r :] keeps P2996's rule.
#include <meta>
template <int N> struct A { static constexpr int v = N; };
template <class T> struct TT { using type = T; };
template <template <class> class C> struct H { using type = C<char>; };
template <auto V> struct Any { static constexpr auto v = V; };
template <const int &R> struct Ref { static constexpr const int &r = R; };
constexpr int three() { return 3; }
constexpr int gv = 5;
enum class E { e1 = 7 };

consteval { std::meta::queue_injection(^^{
  constexpr int x = A<\(std::meta::reflect_constant(3))>::v;
  using t = TT<\(^^int)>::type;
  using h = H<\(^^TT)>::type;
  constexpr auto f = Any<\(^^three)>::v;
  constexpr const int &r = Ref<\(^^gv)>::r;
  constexpr int y = A<\(std::meta::reflect_constant(1)) + 1>::v;
  constexpr E e = Any<\(^^E::e1)>::v;
}); }
static_assert(x == 3 && y == 2);
static_assert(std::is_same_v<t, int> && std::is_same_v<h, TT<char>>);
static_assert(f() == 3 && r == 5 && e == E::e1);

// (Queued tokens are at the block, spec 0.3a.)
constexpr auto rc = std::meta::reflect_constant(4);
consteval { std::meta::queue_injection(^^{   // expected-error {{unparenthesized splice expression cannot be used as a template argument}} expected-note {{in token sequence injected here}}
  constexpr int z = A<[: rc :]>::v;
}); }
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify %s
