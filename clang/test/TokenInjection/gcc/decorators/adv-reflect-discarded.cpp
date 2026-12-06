// Converted from gcc/testsuite/g++.dg/decorators/adv-reflect-discarded.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass %s -o %t
// RUN: %t
// Adversarial round 1, rule 13 (KNOWN_ISSUES 449, 451): a discarded entity
// still exists: a reflection of it may be spliced and queried; members_of
// and the like no longer list it.

#include <meta>
using namespace std::meta;

consteval decorator_result dis(info) { return discard(); }
consteval decorator_result stash(info c) {
  return define_outside(^^{ constexpr std::meta::info \(id("old_", identifier_of(c))) = \(reflect_constant(c)); });
}

@dis @stash struct R { int a = 3; long b; };
@dis @stash int fn(int x) { return x + 1000; }
@dis @stash int var = 5;

constexpr auto n_old = nonstatic_data_members_of(old_R, access_context::unchecked()).size();
static_assert(n_old == 2);
static_assert(identifier_of(old_fn) == "fn");
typename [: old_R :] obj;
int call_old = [: old_fn :](1);
int read_var = [: old_var :];

// A discarded member of a complete class is not listed.
struct C {
  @dis void gone() { }
  int kept() { return 1; }
  @dis static int sgone;
};
consteval bool lists(info cls, std::string_view n) {
  for (info m : members_of(cls, access_context::unchecked()))
    if (has_identifier(m) && identifier_of(m) == n)
      return true;
  return false;
}
static_assert(!lists(^^C, "gone") && !lists(^^C, "sgone") && lists(^^C, "kept"));
static_assert(static_data_members_of(^^C, access_context::unchecked()).size() == 0);

int main() {
  if (obj.a != 3 || call_old != 1001 || read_var != 5)
    __builtin_abort ();
}
