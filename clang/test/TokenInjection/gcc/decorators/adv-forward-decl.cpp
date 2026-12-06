// Converted from gcc/testsuite/g++.dg/decorators/adv-forward-decl.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// Adversarial round 1, rule 6c: members are added to a class only by the
// decorators of its definition; a decorator of a declaration that only
// declares the class may not add members (add_members, on_finalize, the
// additions of an on_definition metafunction).  Its on_definition may still
// run when the class is defined (define_outside, annotations).
// dg2lit: was { dg-prune-output "in token sequence injected here" }

#include <meta>
using namespace std::meta;

consteval decorator_result add(info) { return add_members(^^{ int v; }); }
consteval void late(info c) { queue_injection(c, ^^{ static constexpr int w = 1; }); }
consteval decorator_result fin(info) { return on_finalize(^^late); }
consteval decorator_result def(info) { return on_definition(^^late); }

@add struct S1;			// expected-error {{members are added to 'S1' only by the decorators of its definition}}
struct S1 { };
@fin struct S2;			// expected-error {{'on_finalize' applies to the definition of 'S2'}}
struct S2 { };
@def struct S3;			// expected-error {{members are added to 'S3' only by the decorators of its definition}}
struct S3 { };

// Fine: on_definition that does not add members; decorators of the
// definition after a forward declaration.
consteval decorator_result count_fields(info c) {
  return define_outside(^^{ constexpr int \(id("fields_of_", identifier_of(c))) = 2; });
}
consteval decorator_result on_def(info) { return on_definition(^^count_fields); }
@on_def struct F;
struct F { int a, b; };
static_assert(fields_of_F == 2);
struct Later;
@add struct Later { };
static_assert(sizeof(Later) == sizeof(int));
