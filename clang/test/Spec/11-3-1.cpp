// recon/spec/behavior.md 11.3, example 1: an entity is replaced only at its first declaration.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

#include <meta>
using namespace std::meta;

// 11.1
consteval decorator_result empty(info c) {
  return replace(^^{ struct \(id(identifier_of(c))) { }; });
}

struct Fwd;
@empty struct Fwd { };               // expected-error {{cannot replace 'Fwd': it was declared before this declaration}}
