// recon/spec/behavior.md 7.1, example 1: a decorator is a consteval function taking the info of the
// decorated entity and returning decorator_result; it runs when the entity has been declared.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify %s

// expected-no-diagnostics
#include <meta>
using namespace std::meta;

consteval decorator_result same(info target) { return keep(); }

@same int a();                 // same(^^a) runs when a has been declared

// `same` leaves no trace, so a decorator of the same form shows what the comment says: it runs, it
// receives the reflection of the declared function, and the function is declared at that time.
consteval decorator_result seen(info target) {
  if (!is_function(target) || identifier_of(target) != "w" || type_of(target) != ^^int())
    throw 1;
  annotate(target, reflect_constant(1));
  return keep();
}
@seen int w();
static_assert(annotations_of(^^w).size() == 1);
