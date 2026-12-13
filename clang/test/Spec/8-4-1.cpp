// recon/spec/behavior.md 8.4, example 1: the decorator of a member adds to its class with
// queue_injection(parent_of(m), tokens).

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify %s

// expected-no-diagnostics
#include <meta>
#include <concepts>
using namespace std::meta;

consteval decorator_result acc(info m) {
  queue_injection(parent_of(m), ^^{ int get() const { return \(id(identifier_of(m))); } });
  return keep();
}
struct G { @acc int v = 4; };        // G::get() is added

static_assert(requires(const G g) { { g.get() } -> std::same_as<int>; });
static_assert(type_of(^^G::get) == ^^int() const);
static_assert(parent_of(^^G::get) == ^^G);
