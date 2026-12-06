// Converted from gcc/testsuite/g++.dg/decorators/decorator-result-templates-replace.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass %s -o %t
// RUN: %t
// Structured decorator results on a class template, decorator before the
// template-head: the template is replaced (std::meta::replace) by a new
// template of the same name; the on_finalize chained to the replace is
// transferred to the new template and runs on it.

#include <meta>

using namespace std::meta;

consteval decorator_result checked(info t) {
  return define_outside(^^{ constexpr int r_members
    = \(reflect_constant((int) nonstatic_data_members_of(substitute(t, {^^int}),
                                                         access_context::unchecked()).size())); });
}
consteval decorator_result redef_then(info t) {
  return replace(^^{ template <class T> struct \(id(identifier_of(t))) { T a, b; }; })
	   .with_next(on_finalize(^^checked));
}
@redef_then template <class T> struct R { T only; };
static_assert(r_members == 2);

int main() { R<int> r{1, 2}; if (r.a + r.b != 3) __builtin_abort (); }
