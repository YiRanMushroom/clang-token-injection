// recon/spec/behavior.md 9.1, example 3: only the definition of a class can take members.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify %s

#include <meta>
using namespace std::meta;

// `am` as defined in the first example of 9.1.
consteval decorator_result am(info) {
  return add_members(^^{ using T = int;  int f() { return 1; }  int data;  virtual void v(); });
}

@am int notclass();                  // expected-error {{'add_members' applies to the definition of a class}}
@am struct Fwd;                      // expected-error {{a decorator of a declaration that is not a definition cannot add members to 'Fwd'}}
