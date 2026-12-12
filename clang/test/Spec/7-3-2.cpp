// recon/spec/behavior.md 7.3, example 2: decorators and attributes mix in any order; decorators
// stand before `export`.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify %s

module;
#include <meta>
export module m;
using namespace std::meta;

// Test scaffolding: a record of the runs of `same` (which the example uses without showing it).
struct Log { };
consteval int runs() { return annotations_of(^^Log).size(); }
consteval decorator_result same(info target) {
  annotate(^^Log, reflect_constant(1), true);
  annotate(target, reflect_constant(1));
  return keep();
}

@same @same int h();
static_assert(runs() == 2);
[[nodiscard]] @same int i();
@same [[nodiscard]] int j();
static_assert(annotations_of(^^i).size() == 1 && annotations_of(^^j).size() == 1);
void use() {
  i();                         // expected-warning {{'nodiscard'}}
  j();                         // expected-warning {{'nodiscard'}}
}

@same export int m1();         // OK
static_assert(annotations_of(^^m1).size() == 1);
export @same int m2();         // expected-error {{a decorator stands before 'export', not after it}}
