// recon/spec/behavior.md 11.5, example 1: discard hides the entity after it has been processed; it still exists.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify %s

// expected-no-diagnostics
#include <meta>
#include <type_traits>
using namespace std::meta;

consteval decorator_result alias_old(info c) {
  return define_outside(^^{ using Old = \(c); }).with_next(discard());
}

@alias_old struct B { int v; };
struct B : Old { };                  // OK: the name B is free again; Old still names the first class

static_assert(!std::is_same_v<Old, B>);
static_assert(std::is_base_of_v<Old, B>);
static_assert(std::is_same_v<decltype(Old::v), int> && sizeof(Old) == sizeof(int));
static_assert(nonstatic_data_members_of(^^B, access_context::unchecked()).size() == 0);
static_assert(bases_of(^^B, access_context::unchecked()).size() == 1);
static_assert(B{}.v == 0);
