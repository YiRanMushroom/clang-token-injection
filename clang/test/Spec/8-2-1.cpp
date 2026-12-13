// recon/spec/behavior.md 8.2, example 1: the decorators of a class run at its closing brace: they
// see the written members, bodies are parsed afterwards, and the class is not complete yet.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

#include <meta>
using namespace std::meta;

// `count` as defined in 8.1.
consteval decorator_result count(info c) {
  int n = nonstatic_data_members_of(c, access_context::unchecked()).size();
  return add_members(^^{ static constexpr int n = \(reflect_constant(n)); });
}

@count struct P {
  int x, y;
  int get() { return n; }            // OK: the body is parsed after the decorators; P::n == 2
};
static_assert(P::n == 2);

consteval decorator_result too_early(info c) {
  auto s = size_of(c);               // expected-note {{in call to 'size_of(^^TE)'}}
  return keep();
}
// The example does not apply too_early; the exception makes the decorated declaration an error.
@too_early struct TE { };            // expected-error {{reflection not suitable for size_of}}
