// Converted from gcc/testsuite/g++.dg/decorators/open-entity-frozen.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// Decorators on the open entity: once a class is complete (after its work
// queue), add_members and queue_injection into it from an on_finalize or
// on_definition metafunction follow the rule of deferred class completion:
// what would change the class (a data member) is an error, member functions
// may be added; a decorator of another declaration cannot add to a class.

#include <meta>

using info = std::meta::info;
using namespace std::meta;

consteval decorator_result late_add(info c) {
  return add_members(^^{ int y; });	// expected-error {{cannot add a non-static data member to the complete class 'A'}}
}
consteval decorator_result fin_add(info) { return on_finalize(^^late_add); }
@fin_add struct A { int x; };	// expected-note {{'A' is complete since its definition}}

consteval void late_inject(info c) {
  queue_injection(c, ^^{ int y; });	// expected-error {{cannot add a non-static data member to the complete class 'B'}}
}
consteval decorator_result fin_inject(info) { return on_finalize(^^late_inject); }
@fin_inject struct B { int x; };	// expected-note {{'B' is complete since its definition}}

consteval decorator_result def_add(info) { return on_definition(^^late_add); }
// A decorator of a declaration that only declares the class adds nothing
// (adversarial round 1, rule 6c).
@def_add struct C;		// expected-error {{members are added to 'C' only by the decorators of its definition}}
struct C { int x; };

// A decorator of a later declaration cannot add to a complete class.
struct D { int x; };
consteval decorator_result add_to_d(info) {
  return add_members(^^{ int y; });
}
@add_to_d int d_marker;		// expected-error {{'add_members' applies to the definition of a class}}

// Not frozen while open: the same metafunction run by on_class_completing.
consteval decorator_result completing_add(info) { return on_class_completing(^^late_add); }
@completing_add struct E { int x; };
static_assert(sizeof(E) == 2 * sizeof(int));

// Member functions may be added to the complete class.
consteval decorator_result late_fn(info c) {
  return add_members(^^{ constexpr int twice() const { return 2 * x; } });
}
consteval decorator_result fin_fn(info) { return on_finalize(^^late_fn); }
@fin_fn struct F { int x; };
static_assert(F{4}.twice() == 8);

// dg2lit: was { dg-prune-output "in token sequence injected here" }
