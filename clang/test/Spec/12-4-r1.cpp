// recon/spec/behavior.md 12.4 (SPEC-FE-REVIEW-1213): a decorator after the head of a function template
// runs on each specialization when it is first named (also in decltype), before its body is
// instantiated: it may set_body, it may not replace the specialization.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

#include <meta>
using namespace std::meta;
// 12.4: a decorator after the head of a function template runs on each
// specialization before its body is instantiated: it may set_body.
consteval decorator_result twice_body(info f) {
  set_body(f, ^^{ { return \(parameters_of(f)[0]) * 2; } });
  return keep();
}
template <class T> @twice_body constexpr T dbl(T t) { return t; }
static_assert(dbl(21) == 42);
static_assert(dbl(1.5) == 3.0);
// First named in an unevaluated operand: it runs then.
consteval decorator_result count(info f) {
  queue_injection(^^{ constexpr bool \(id("seen_", display_string_of(template_arguments_of(f)[0]))) = true; });
  return keep();
}
template <class T> @count T g(T t) { return t; }
using GL = decltype(g(1L));
static_assert(seen_long);
// It may not replace the specialization.
consteval decorator_result rep(info) { return replace(^^{ int h(int); }); }
template <class T> @rep T h(T t) { return t; }  // expected-error {{a specialization of the function template 'h<int>' cannot be replaced}}
int hv = h(1);
