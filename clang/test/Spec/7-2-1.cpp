// recon/spec/behavior.md 7.2, example 1: arguments are given by an expression whose value is the
// decorator (a call, an object, a braced initializer, a parenthesized expression).

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify %s

// expected-no-diagnostics
#include <meta>
using namespace std::meta;

struct Maker {
  int k;
  consteval decorator_result operator()(info target) const;
};
consteval Maker make(int k) { return Maker{k}; }
constexpr Maker five{5};

// The example only declares operator(); this definition records k on the decorated entity.
consteval decorator_result Maker::operator()(info target) const {
  annotate(target, reflect_constant(k));
  return keep();
}

@make(4) int d();              // make(4) is evaluated; its result is the decorator
@five int e();                 // an object
@Maker{ .k = 6 } int f();      // a braced initializer; the constructed object is the decorator
@(make(2 + 4)) int g();        // any expression, in parentheses

consteval bool tagged(info fn, int k) {
  auto a = annotations_of(fn);
  return a.size() == 1 && extract<int>(a[0]) == k;
}
static_assert(tagged(^^d, 4));
static_assert(tagged(^^e, 5));
static_assert(tagged(^^f, 6));
static_assert(tagged(^^g, 6));
