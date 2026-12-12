// recon/spec/behavior.md 9.2, example 2: define_outside for a class nested in a class: the
// declarations go to the namespace of the outermost class, after that class is complete.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify %s

// expected-no-diagnostics
#include <meta>
#include <string_view>
using namespace std::meta;

// Test scaffolding: whether a class has a member with a given name.
consteval bool has_member(info c, std::string_view name) {
  for (info m : members_of(c, access_context::unchecked()))
    if (has_identifier(m) && identifier_of(m) == name)
      return true;
  return false;
}

namespace n {
  // `fac` as defined in the first example of 9.2.
  consteval decorator_result fac(info c) {
    return define_outside(^^{ \(c) \(id("make_", identifier_of(c)))(); });
  }
}

namespace n {
  struct Outer {
    @fac struct In { };
  };                                 // here:  Outer::In make_In();   in namespace n, not in Outer
  static_assert(type_of(^^make_In) == ^^Outer::In());
  static_assert(is_complete_type(^^Outer));
}
static_assert(parent_of(^^n::make_In) == ^^n);
static_assert(has_member(^^n::Outer, "In") && !has_member(^^n::Outer, "make_In"));
