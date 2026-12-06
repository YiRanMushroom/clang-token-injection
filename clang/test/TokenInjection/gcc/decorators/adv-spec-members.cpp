// Converted from gcc/testsuite/g++.dg/decorators/adv-spec-members.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass -Xclang -fdecorator-eager-instantiation -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// Adversarial round 1, rules 7 and 13 for members of class template
// specializations, which their decorators may replace or discard per
// specialization (Replace at instantiation): what cannot be discarded is
// refused there too; a member replaced per specialization no longer
// exists (only == and display_string_of), a discarded one does.
// dg2lit: was { dg-prune-output "in token sequence injected here" }

#include <meta>
using namespace std::meta;

consteval decorator_result dis(info) { return discard(); }
consteval decorator_result to_long(info m) { return replace(^^{ long \(id(identifier_of(m))); }); }

template <class T> struct A {
  @dis T m;			// expected-error {{a non-static data member cannot be discarded}}
  int k;
};
A<int> a;

struct VB { virtual int f() { return 0; } };
template <class T> struct V : VB {
  @dis int f() override { return 1; }	// expected-error {{a virtual function cannot be discarded}}
};
V<int> v;

consteval decorator_result stash(info m) {
  return define_outside(^^{ constexpr std::meta::info \(id("old_", identifier_of(m))) = \(reflect_constant(m)); });
}
template <class T> struct R {
  @stash @to_long T x;
  @stash @dis static int s;
};
R<int> r;
constexpr auto n = display_string_of(old_x);
constexpr auto t = type_of(old_x);	// expected-error-re {{'type_of' applied to a reflection of {{.*}} which was replaced}}
constexpr auto s_id = identifier_of(old_s);	// a discarded member still exists
static_assert(s_id == "s");
