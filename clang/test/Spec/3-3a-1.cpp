// recon/spec/behavior.md 3.3a, example 1: a default argument access_context::current() of the implementation is evaluated at the expansion: its scope is the function the macro is expanded in.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify %s

// expected-no-diagnostics
#include <meta>
using namespace std::meta;

consteval token_sequence ret_impl(token_sequence, token_sequence args,
                                  access_context ctx = access_context::current()) {
  info f = ctx.scope();                        // the function the macro is expanded in
  // Added in place of the example's "...": the check of f, and a result.
  if (!is_function(f) || identifier_of(f) != "user")
    throw "ctx.scope() is not the function the macro is expanded in";
  return ^^{ (\(args)) + 1 };
}
consteval ret!(auto... args) = ret_impl;

// Added: a function that the macro is expanded in.
constexpr int user(int x) { return ret!(x); }
static_assert(user(1) == 2);
