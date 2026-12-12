// recon/spec/behavior.md 9 (before 9.1), example 1: several results are joined with .with_next
// and all are applied.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify %s

// expected-no-diagnostics
#include <meta>
using namespace std::meta;

// The example is one return statement: it is the body of this decorator.
consteval decorator_result joined(info) {
  return add_members(^^{ int v = 7; }).with_next(define_outside(^^{ int helper(); }));
}
@joined struct J { };

static_assert(J{}.v == 7);
static_assert(type_of(^^J::v) == ^^int);
static_assert(type_of(^^helper) == ^^int());
static_assert(parent_of(^^helper) == ^^::);
