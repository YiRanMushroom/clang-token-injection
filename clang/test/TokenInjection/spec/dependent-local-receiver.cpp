// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -verify %s
// expected-no-diagnostics
//
// Spec 3a.2, 3a.5: in a body read at the instantiation (with the option),
// the receiver of a macro call may be a local whose type depends on a
// template parameter (auto u = t.same!();): its type is known with the
// arguments, so the call is chosen and expanded there, and what it declares
// is declared for the code after it (GAP-P-READ-DEPENDENT-LOCAL-RECEIVER,
// from macros/region.cpp m1).
#include <meta>
using seq = std::meta::token_sequence;

consteval seq same(seq r, seq) { return ^^{ (\(r)) }; } consteval same!(this ..., ...) = same;
consteval seq decl_v(seq r, seq a) { return ^^{ int \(a) = (\(r)).v; }; } consteval decl_v!(this ..., ...) = decl_v;
struct HasV { int v = 4; };

// Deduced from the initializer.
template <class T> constexpr int m1(T t) {
  auto u = t.same!();
  u.decl_v!(k);
  auto w = u.same!();
  return k + w.v;
}
static_assert(m1(HasV{}) == 8);

// Declared with a type that depends on the parameter.
template <class T> constexpr int m2(T t) {
  const T &r = t;
  r.decl_v!(k);
  return k;
}
static_assert(m2(HasV{}) == 4);
