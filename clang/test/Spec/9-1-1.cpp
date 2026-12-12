// recon/spec/behavior.md 9.1, example 1: add_members parses the tokens as members at the end of
// the class: a member declaration before does not see them, a function body does.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify %s

#include <meta>
using namespace std::meta;

consteval decorator_result am(info) {
  return add_members(^^{ using T = int;  int f() { return 1; }  int data;  virtual void v(); });
}

@am struct S {
  T early;                           // expected-error {{unknown type name 'T'}}
  int body() { return f() + T{}; }   // OK: bodies are parsed after the class is complete
};
