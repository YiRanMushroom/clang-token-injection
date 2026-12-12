// recon/spec/behavior.md 9.3, example 2: on_definition runs its function when the entity gets its
// definition, which may be later than the decorated declaration.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -ftoken-reflections \
// RUN:   -fsyntax-only -Xclang -verify %s

// expected-no-diagnostics
#include <meta>
using namespace std::meta;

// Test scaffolding: a record of what ran, in order.
struct Log { };
consteval void log(int code) { annotate(^^Log, reflect_constant(code), true); }
consteval int runs() { return annotations_of(^^Log).size(); }
consteval int entry(int i) { return extract<int>(annotations_of(^^Log)[i]); }

// In place of the example's comment, def uses function_body_of(f) and records 1 when the body is
// the one written below.
consteval void def(info f) { /* function_body_of(f) works here */
  log(body_tokens_of(function_body_of(f)) == ^^{ { return 1; } } ? 1 : 0);
}
consteval decorator_result od(info) { return on_definition(^^def); }

@od int h();                     // nothing yet
static_assert(runs() == 0);
int h() { return 1; }            // def runs after this definition
static_assert(runs() == 1 && entry(0) == 1);
