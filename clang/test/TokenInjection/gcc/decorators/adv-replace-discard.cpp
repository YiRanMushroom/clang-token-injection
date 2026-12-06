// Converted from gcc/testsuite/g++.dg/decorators/adv-replace-discard.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass %s -o %t
// RUN: %t
// Adversarial round 1, rule 5 (reproducer 21): a discard by an earlier
// decorator is not lost when a later decorator replaces the declaration: it
// goes to the replacement, as the hooks do.  In the other order the
// replacement is discarded by the decorator that runs on it.

#include <meta>
using namespace std::meta;

consteval decorator_result dis(info) { return discard(); }
consteval decorator_result keep_alias(info c) {
  return define_outside(^^{ using \(id("Old_", identifier_of(c))) = \(id(identifier_of(c))); });
}
consteval decorator_result rep(info c) { return replace(^^{ struct \(id(identifier_of(c))) { long z; char y; }; }); }

@dis @keep_alias @rep struct S { int a; };	// keep_alias's define_outside goes to the replacement, runs before the discard
struct S { char c; };				// allowed: the replacement was discarded
static_assert(sizeof(S) == 1);
static_assert(sizeof(Old_S) == 2 * sizeof(long));

@rep @dis struct T { int a; };			// dis runs on the replacement
struct T { char c; };
static_assert(sizeof(T) == 1);

// A chain: the discard survives two replaces.
consteval decorator_result rep2(info c) { return replace(^^{ @rep struct \(id(identifier_of(c))) { int q; }; }); }
@dis @rep2 struct U { int a; };
struct U { char c; };
static_assert(sizeof(U) == 1);

int main() { }
