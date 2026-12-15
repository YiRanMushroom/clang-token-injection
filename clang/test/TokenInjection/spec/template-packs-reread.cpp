// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify %s
// expected-no-diagnostics
//
// Spec 3a.2 (-fexperimental-macro-support), packs: a pack expansion that
// holds a macro call is expanded first, and each element's copy of the
// pattern is read on its own, with that element's type known; in a function
// body and in the parts read late outside one (a variable template's
// initializer, a default argument, a noexcept specifier). A part whose
// tokens are all in brackets pairs them as written.
#include <meta>
using seq = std::meta::token_sequence;
consteval seq si(seq, seq) { return ^^{ 1 }; }
consteval seq sd(seq, seq) { return ^^{ 2 }; }
consteval show!(int) = si;
consteval show!(double) = sd;
constexpr int sum(auto... a) { return (a + ... + 0); }

// The spec's example, as a fold in a function body.
template <class... Ts> constexpr int g(Ts... ts) { return (show!(ts) + ... + 0); }
static_assert(g(1, 2.5) == 3 && g(2.5, 2.5, 1) == 5);
template <class... Ts> constexpr int h(Ts... ts) {
  int s = 0;
  ((s = s * 10 + show!(ts)), ...);
  return s;
}
static_assert(h(1, 2.5, 1) == 121);

// A variable template's initializer: a fold, a call's arguments.
template <class... Ts> constexpr int fold = (show!(Ts{}) * ... * 1);
static_assert(fold<double, double, int> == 4);
template <class... Ts> constexpr int unary = (show!(Ts{}) + ...);
static_assert(unary<double, int> == 3);
template <class... Ts> constexpr int args = sum(show!(Ts{})...);
static_assert(args<double, int, double> == 5);

// A default argument and a noexcept specifier.
template <class... Ts> constexpr int dflt(int x = (show!(Ts{}) + ... + 0)) { return x; }
static_assert(dflt<int, double>() == 3);
template <class... Ts> void ne() noexcept(((show!(Ts{}) == 1) && ...)) {}
static_assert(noexcept(ne<int, int>()) && !noexcept(ne<int, double>()));

// A static data member of a class whose member list is read late.
template <class... Ts> struct P { static constexpr int v = (show!(Ts{}) + ... + 0); };
static_assert(P<double, int>::v == 3);

// A generic lambda's own pack.
template <class... Ts> constexpr int lam(Ts... ts) {
  return [](auto... xs) { return (show!(xs) * ... * 1); }(ts...);
}
static_assert(lam(2.5, 2.5, 1) == 4);

// Parts all in brackets, without a pack.
template <class T> constexpr int paren = (show!(T{}));
static_assert(paren<double> == 2);
template <class T> constexpr int paren2 = (1 * show!(T{}));
static_assert(paren2<double> == 2);
