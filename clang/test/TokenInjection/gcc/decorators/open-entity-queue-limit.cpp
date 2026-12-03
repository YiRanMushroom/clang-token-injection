// Converted from gcc/testsuite/g++.dg/decorators/open-entity-queue-limit.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// Decorators on the open entity: the work queue of a class has at most 256
// rounds; a metafunction that attaches itself again forever is an error
// that names the most recent metafunctions.

#include <meta>

using info = std::meta::info;
using namespace std::meta;

consteval decorator_result again(info) { return on_class_completing(^^again); }

consteval decorator_result start(info) { return on_class_completing(^^again); }

@start struct Forever { int x; };	// expected-error {{the work queue of 'Forever' is not empty after 256 rounds}}
// expected-note-re@-1 {{again{{.}}info{{.}}' was attached again in the last round}}

// A queue that ends is fine, however many rounds it has.
template <int N>
consteval decorator_result countdown(info) {
  if constexpr (N > 0)
    return on_class_completing(^^countdown<N - 1>);
  else
    return add_members(^^{ static constexpr bool done = true; });
}
consteval decorator_result long_queue(info) { return on_class_completing(^^countdown<250>); }
@long_queue struct Finite { };
static_assert(Finite::done);
