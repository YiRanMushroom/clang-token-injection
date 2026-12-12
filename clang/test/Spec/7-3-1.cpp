// recon/spec/behavior.md 7.3, example 1: after `@` stands a name, a qualified name, a name with
// template arguments; any other expression needs parentheses.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify %s

// expected-no-diagnostics
#include <meta>
using namespace std::meta;

// The names the example uses without showing them. Each decorator records on the entity which one
// ran: same 1, other 2, ns::same 10, plus<N> N.
consteval decorator_result same(info target) { annotate(target, reflect_constant(1)); return keep(); }
consteval decorator_result other(info target) { annotate(target, reflect_constant(2)); return keep(); }
namespace ns {
  consteval decorator_result same(info target) { annotate(target, reflect_constant(10)); return keep(); }
}
constexpr bool cond = true;

template <int N> consteval decorator_result plus(info target);
template <int N> consteval decorator_result plus(info target) {
  annotate(target, reflect_constant(N));
  return keep();
}

@same int a();
@ns::same int b();             // qualified
@plus<3> int c();              // template arguments
@(cond ? same : other) int h();   // another expression: parentheses

consteval bool tagged(info fn, int k) {
  auto a = annotations_of(fn);
  return a.size() == 1 && extract<int>(a[0]) == k;
}
static_assert(tagged(^^a, 1));
static_assert(tagged(^^b, 10));
static_assert(tagged(^^c, 3));
static_assert(tagged(^^h, 1));
