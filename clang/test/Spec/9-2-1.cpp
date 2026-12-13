// recon/spec/behavior.md 9.2, example 1: define_outside parses the tokens as declarations right
// after the entity, in the scope the entity was declared in (a namespace, a block).

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

#include <meta>
using namespace std::meta;

namespace n {
  consteval decorator_result fac(info c) {
    return define_outside(^^{ \(c) \(id("make_", identifier_of(c)))(); });
  }

  @fac struct W { };                 // right after W:  W make_W();   in namespace n
  static_assert(type_of(^^make_W) == ^^W());
}
static_assert(parent_of(^^n::make_W) == ^^n);

void f() {
  // The compiler warns that `L make_L();` in a block is a function declaration, which it is meant
  // to be.
  // expected-warning@+1 {{empty parentheses interpreted as a function declaration}}
  @n::fac struct L { };              // right after L:  L make_L();   in this block
  L (*made)() = &make_L;
}
// Not at namespace scope:
using Outside = decltype(make_L);    // expected-error {{use of undeclared identifier 'make_L'}}
