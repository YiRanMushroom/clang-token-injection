// O6 (spec 3a.2): a pattern holding a macro call is copied for each element
// of the pack it names; a name the pattern declares hides the pack (a lambda
// parameter, a local of a lambda body), and is not copied as the pack.
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify %s
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify %s
// expected-no-diagnostics
#include <meta>
using seq = std::meta::token_sequence;
consteval seq id_impl(seq, seq a) { return a; }
consteval id!(...) = id_impl;

template <class... Ts> constexpr int f(Ts... ts) {
  return ([](int ts) { return ts * 2; }(id!(ts)) + ...);
}
static_assert(f(1, 2) == 6);
template <class... Ts> constexpr int g(Ts... ts) {
  return ([](int x) { int ts = x; return ts * 2; }(id!(ts)) + ...);
}
static_assert(g(1, 2) == 6);
// A local that is never used still hides the pack where it is declared.
template <class... Ts> constexpr int u(Ts... ts) {
  return ([](int x) { int ts = 0; return x; }(id!(ts)) + ...);
}
static_assert(u(1, 2) == 3);
struct M { int ts; };
template <class... Ts> constexpr int h(Ts... ts) { return (M{id!(ts)}.ts + ...); }
static_assert(h(1, 2) == 3);
template <class... Ts> constexpr int k(Ts... ts) { return ((M{.ts = id!(ts)}).ts + ...); }
static_assert(k(1, 2) == 3);
