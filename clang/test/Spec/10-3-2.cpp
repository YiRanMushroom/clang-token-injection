// recon/spec/behavior.md 10.3, example 2: the decorator of a member may add a base to the class
// while it is open.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify %s

// expected-no-diagnostics
#include <meta>
#include <type_traits>
using namespace std::meta;

// `Base` as defined in the first example of 10.3.
struct Base { };

consteval decorator_result needs_base(info member) {
  add_base(parent_of(member), ^^Base);       // OK: called by the decorator of a member
  return keep();
}
struct E { @needs_base int x; };             // E derives from Base

static_assert(std::is_base_of_v<Base, E>);
static_assert(bases_of(^^E, access_context::unchecked()).size() == 1);
