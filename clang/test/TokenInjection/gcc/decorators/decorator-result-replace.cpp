// Converted from gcc/testsuite/g++.dg/decorators/decorator-result-replace.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass %s -o %t
// RUN: %t
// Structured decorator results: redef replaces the class
// (std::meta::replace); operations take effect at once and the next
// decorator sees them: one that ran before has its additions in the class
// redef reads, one that has not run yet runs on the new class.

#include <meta>

using namespace std::meta;

consteval std::size_t fields(info c) {
  return nonstatic_data_members_of(c, access_context::unchecked()).size();
}

// Replaces the class with { int z = 3; }.
consteval decorator_result redef(info c) {
  return replace(^^{ struct \(id(identifier_of(c))) { int z = 3; }; });
}
consteval decorator_result addm(info) { return add_members(^^{ int y = 4; }); }
@addm @redef struct X { int x; };	// y added, then replaced: { z }, y goes over (11.2)
@redef @addm struct Y { int x; };	// replaced: { z }, then y added
static_assert(fields(^^X) == 2);
static_assert(fields(^^Y) == 2);

int main() { X x; Y y; if (x.z != 3 || y.z != 3 || y.y != 4) __builtin_abort (); }
