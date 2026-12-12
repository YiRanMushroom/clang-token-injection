// recon/spec/behavior.md 10.1, example 2: any code that may have side effects can annotate any
// entity.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify %s

// expected-no-diagnostics
#include <meta>
using namespace std::meta;

struct SomeOtherClass { };
consteval { annotate(^^SomeOtherClass, reflect_constant(1)); }   // OK

static_assert(annotations_of(^^SomeOtherClass).size() == 1);
static_assert(extract<int>(annotations_of(^^SomeOtherClass)[0]) == 1);
