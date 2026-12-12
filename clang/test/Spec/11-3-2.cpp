// recon/spec/behavior.md 11.3, example 2: replace cannot be joined with add_members in one result.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

#include <meta>
using namespace std::meta;

consteval decorator_result r3(info) {
  return replace(^^{ struct Z { }; }).with_next(add_members(^^{ int v; }));
}
@r3 struct Z { };                    // expected-error {{'replace' cannot be combined with 'add_members' in one result}}
