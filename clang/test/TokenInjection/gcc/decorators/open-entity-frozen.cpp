// Converted from gcc/testsuite/g++.dg/decorators/open-entity-frozen.C by dg2lit.py
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fmetaclass -fsyntax-only -verify -verify-ignore-unexpected=note %s
// Decorators on the open entity: once a class is complete (after its work
// queue) it is frozen: add_members and queue_injection into it are errors,
// from an on_finalize or on_definition metafunction or from a decorator of
// another declaration.

#include <meta>

using info = std::meta::info;
using namespace std::meta;

consteval decorator_result late_add(info c) {
  return add_members(^^{ int y; });
}
consteval decorator_result fin_add(info) { return on_finalize(^^late_add); }
@fin_add struct A { int x; };	// expected-error {{class 'A' is already complete: 'add_members' after its work queue}}

consteval void late_inject(info c) {
  queue_injection(c, ^^{ int y; });	// expected-error {{class 'B' is already complete: 'queue_injection' after its work queue}}
}
consteval decorator_result fin_inject(info) { return on_finalize(^^late_inject); }
@fin_inject struct B { int x; };

consteval decorator_result def_add(info) { return on_definition(^^late_add); }
@def_add struct C;		// expected-error {{class 'C' is already complete: 'add_members' after its work queue}}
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

// dg2lit: was { dg-prune-output "members can be added by the decorators" }
