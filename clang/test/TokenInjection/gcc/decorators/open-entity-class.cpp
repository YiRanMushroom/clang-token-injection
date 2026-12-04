// Converted from gcc/testsuite/g++.dg/decorators/open-entity-class.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -Xclang -fdecorators %s -o %t
// RUN: %t
// Decorators on the open entity: a class decorator runs at the closing
// brace of the member-specification, on the real class (not a prototype),
// which is not complete yet; members_of and nonstatic_data_members_of see
// the members declared so far; add_members is parsed into the class at
// once, so the next decorator sees the new members.

#include <meta>

using info = std::meta::info;
using namespace std::meta;

consteval int ndata(info c) {
  return nonstatic_data_members_of(c, access_context::unchecked()).size();
}

struct S;
consteval decorator_result is_real(info c) {
  if (c != ^^S)
    throw "not the real class";
  if (is_complete_type(c))
    throw "complete already";
  if (ndata(c) != 2)
    throw "members not visible";
  return keep();
}

consteval decorator_result add_z(info c) {
  return add_members(^^{ int z = 3; });
}

// Runs after add_z (decorators apply in the order written): sees z.
consteval decorator_result count(info c) {
  return add_members(^^{ static constexpr int n = \(std::meta::reflect_constant(ndata(c))); });
}

@is_real @add_z @count struct S { int x; int y; };

static_assert(S::n == 3);
static_assert(sizeof(S) == 3 * sizeof(int));
static_assert(is_complete_type(^^S));

// The same in a class nested in another one and in a local class.
struct Outer {
  @add_z @count struct In { int a, b; };
};
static_assert(Outer::In::n == 3);

consteval decorator_result count_fn(info c) {
  return add_members(^^{ int count () const { return \(std::meta::reflect_constant(ndata(c))); } });
}

int main() {
  S s{1, 2};
  @add_z @count_fn struct L { int a; long b; };
  L l{};
  return s.z + l.z + l.count () - 9;
}
