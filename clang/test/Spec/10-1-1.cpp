// recon/spec/behavior.md 10.1, example 1: annotate adds an annotation, as if [[= value]] had been
// written on the entity.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify %s

// expected-no-diagnostics
#include <meta>
using namespace std::meta;

consteval decorator_result tag(info e) {
  annotate(e, reflect_constant(7));          // as if [[=7]] were written on e
  return keep();
}
@tag int a();

// The same written out, to compare with.
[[=7]] int written();
static_assert(annotations_of(^^a).size() == 1);
static_assert(extract<int>(annotations_of(^^a)[0]) == 7);
static_assert(type_of(annotations_of(^^a)[0]) == type_of(annotations_of(^^written)[0]));
static_assert(constant_of(annotations_of(^^a)[0]) == constant_of(annotations_of(^^written)[0]));
