// Converted from gcc/testsuite/g++.dg/decorators/on-derived.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass %s -o %t
// RUN: %t
// on_derived: a metafunction attached to a class runs, for every class defined afterwards that has it as a base (direct or indirect, once per derived class), with a reflection of the derived class at its closing brace before it is completed (it may add members); for a derived class template, per specialization

#include <meta>
#include <string>
#include <vector>

using namespace std::meta;

std::vector<std::string> &registry() {
  static std::vector<std::string> r;
  return r;
}

consteval decorator_result reg(info d) {
  at_runtime(^^{ registry().push_back(\(str_lit(display_string_of(d)))); });
  return add_members(^^{
    static constexpr const char *registered_as = \(str_lit(display_string_of(d)));
  });
}
consteval decorator_result registry_root(info) { return on_derived(^^reg); }

@registry_root struct Base { virtual ~Base() = default; };
struct D1 : Base { };
struct D2 : D1 { };          // indirect: runs too (once)
struct M : D1, Base { };     // two paths to Base: once  // expected-warning {{inaccessible}}
template <class T> struct DT : D1 { T v; };
DT<int> dti;
DT<long> dtl;

constexpr bool eq(const char *a, const char *b) {
  while (*a && *a == *b) { ++a; ++b; }
  return *a == *b;
}
static_assert(eq(D1::registered_as, "D1"));
static_assert(eq(D2::registered_as, "D2"));
static_assert(eq(DT<int>::registered_as, "DT<int>"));

int main() {
  // D1, D2, M, DT<int>, DT<long>; Base itself is not derived from itself.
  if (registry().size() != 5)
    {
      for (auto &s : registry())
	__builtin_printf("%s\n", s.c_str());
      __builtin_abort();
    }
}
