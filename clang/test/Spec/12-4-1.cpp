// recon/spec/behavior.md 12.4, example 1: a decorator after the head of a function template runs on each specialization when it is first used.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify %s

// expected-no-diagnostics
#include <meta>
#include <string_view>
using namespace std::meta;

consteval bool declared(std::string_view name) {
  for (info m : members_of(^^::, access_context::unchecked()))
    if (has_identifier(m) && identifier_of(m) == name)
      return true;
  return false;
}

// d: annotates the specialization it runs on, and declares  d_ran_<argument>  after it. Running twice for one
// specialization would declare that twice.
consteval decorator_result d(info f) {
  annotate(f, reflect_constant(display_string_of(template_arguments_of(f)[0]) == "int" ? 1 : 2));
  return define_outside(^^{ constexpr bool \(id("d_ran_", display_string_of(template_arguments_of(f)[0]))) = true; });
}

template <class T> @d T fn(T);       // d runs on each specialization of fn when it is first used

static_assert(!declared("d_ran_int") && !declared("d_ran_long"));
int a = fn(1);
static_assert(declared("d_ran_int") && !declared("d_ran_long"));
int b = fn(2);                       // not again
long c = fn(3L);
static_assert(declared("d_ran_long"));

static_assert(annotations_of(^^fn<int>).size() == 1 && extract<int>(annotations_of(^^fn<int>)[0]) == 1);
static_assert(annotations_of(^^fn<long>).size() == 1 && extract<int>(annotations_of(^^fn<long>)[0]) == 2);
