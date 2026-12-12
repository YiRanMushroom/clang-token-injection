// recon/spec/behavior.md 7.5, example 1: an enumerator can be decorated.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify %s

// expected-no-diagnostics
#include <meta>
#include <string_view>
using namespace std::meta;

// `label` is not shown in the example: it makes a decorator that records the length of the label on
// the entity, and fails unless the entity is an enumerator named green.
consteval auto label(std::string_view text) {
  return [=](info e) consteval -> decorator_result {
    if (!is_enumerator(e) || identifier_of(e) != "green")
      throw 1;
    annotate(e, reflect_constant(int(text.size())));
    return keep();
  };
}

enum class Color { red, @label("light green") green, blue };   // label(^^Color::green) runs

static_assert(annotations_of(^^Color::green).size() == 1);
static_assert(extract<int>(annotations_of(^^Color::green)[0]) == 11);
static_assert(annotations_of(^^Color::red).size() == 0 && annotations_of(^^Color::blue).size() == 0);
static_assert(int(Color::red) == 0 && int(Color::green) == 1 && int(Color::blue) == 2);
