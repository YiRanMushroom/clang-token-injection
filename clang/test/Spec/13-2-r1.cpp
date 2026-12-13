// recon/spec/behavior.md 13.2 (SPEC-FE-REVIEW-1213): an info decorator that a token decorator brings in
// with then runs as one written at the same place: after the template-head on each specialization,
// before it once on the template.
// expected-no-diagnostics

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

#include <meta>
using namespace std::meta;
consteval decorator_result add_id(info c) {
  return add_members(^^{ int id = 0; static constexpr bool on_spec = \(reflect_constant(has_template_arguments(c))); });
}
consteval decorator_result entity(token_sequence) { return then(^^add_id); }
template <class T> @entity struct Y { };
static_assert(Y<int>::on_spec && Y<char>::on_spec);
int y = Y<int>{}.id;
@entity template <class T> struct X { };
static_assert(!X<int>::on_spec);
int x = X<int>{}.id;
