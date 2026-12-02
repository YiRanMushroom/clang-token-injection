// Converted from gcc/testsuite/g++.dg/decorators/decorator-result-remove.C by dg2lit.py
// REQUIRES: token-injection-run
// RUN: %clangxx -std=c++26 -freflection -ftoken-injection -fmetaclass %s -o %t
// RUN: %t
// Structured decorator results on the open class (ported from the prototype
// model's deferred redefine): redef replaces the body with remove +
// add_members; operations take effect at once and the next decorator sees
// them.

#include <meta>

using namespace std::meta;

consteval std::size_t fields(info c) {
  return nonstatic_data_members_of(c, access_context::unchecked()).size();
}

// Replaces every data member with { int z = 3; }.
consteval decorator_result redef(info c) {
  for (info m : nonstatic_data_members_of(c, access_context::unchecked()))
    remove(m);
  return add_members(^^{ int z = 3; });
}
consteval decorator_result addm(info) { return add_members(^^{ int y = 4; }); }
@redef @addm struct X { int x; };	// y added, then all replaced: { z }
@addm @redef struct Y { int x; };	// replaced: { z }, then y added
static_assert(fields(^^X) == 1);
static_assert(fields(^^Y) == 2);

int main() { X x; Y y; if (x.z != 3 || y.z != 3 || y.y != 4) __builtin_abort (); }
