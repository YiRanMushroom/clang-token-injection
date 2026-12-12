// recon/spec/behavior.md 9.2, example 3: the second argument of define_outside names the
// namespace the declarations go to.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify %s

// expected-no-diagnostics
#include <meta>
using namespace std::meta;

namespace other { }

consteval decorator_result into(info) { return define_outside(^^{ int g; }, ^^other); }   // other::g

// The example does not apply `into`.
namespace here {
  @into int target();
}

static_assert(type_of(^^other::g) == ^^int);
static_assert(parent_of(^^other::g) == ^^other);
