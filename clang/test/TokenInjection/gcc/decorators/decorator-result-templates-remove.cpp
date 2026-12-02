// Converted from gcc/testsuite/g++.dg/decorators/decorator-result-templates-remove.C by dg2lit.py
// REQUIRES: token-injection-run
// RUN: %clangxx -std=c++26 -freflection -ftoken-injection -fmetaclass %s -o %t
// RUN: %t
// Structured decorator results on a class template, decorator before the
// template-head (ported from the prototype model's redefine): the decorator
// adds template code to the open pattern, here a consteval block that
// removes the written data members of each specialization when it is
// instantiated (members_of does not apply to the template itself) and the
// new members; then an on_finalize runs on the final template.

#include <meta>

using namespace std::meta;

consteval decorator_result checked(info t) {
  return define_outside(^^{ constexpr int r_members
    = \(reflect_constant((int) nonstatic_data_members_of(substitute(t, {^^int}),
                                                         access_context::unchecked()).size())); });
}
consteval decorator_result redef_then(info t) {
  return add_members(^^{
      consteval {
	for (std::meta::info m
	       : std::meta::nonstatic_data_members_of(^^\id(identifier_of(t)),
			 std::meta::access_context::unchecked()))
	  std::meta::remove(m);
      }
      T a, b;
    }).with_next(on_finalize(^^checked));
}
@redef_then template <class T> struct R { T only; };
static_assert(r_members == 2);

int main() { R<int> r{1, 2}; if (r.a + r.b != 3) __builtin_abort (); }
