// Converted from gcc/testsuite/g++.dg/decorators/class-head-extras-needs-remove.C by dg2lit.py
// REQUIRES: cxx-stdlib
// UNSUPPORTED: true
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass -Xclang -ftoken-reflections -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// X2 decorators (needs std::meta::remove: the decorator drops the declarators) — the whole written declaration is the prototype (base-clause, final, attributes, alignas, declarators after the `}`); the decorator re-emits what it wants (declaration_tokens_of gives all of it)

#include <meta>
#include <type_traits>

using seq = std::meta::token_sequence;

// Re-emits the declaration unchanged.
consteval auto same(std::meta::info proto) -> seq { return declaration_tokens_of(proto); }

// Dropped by the decorator, they are not declared.
consteval auto class_only(std::meta::info proto) -> seq {
  return ^^{ struct \(std::meta::id(identifier_of(proto))) { }; };
}
@class_only struct W { } w_obj;
W w2;
decltype(w_obj) w3;                             // expected-error-re {{{{(not declared|does not name a type)}}}}
