// Converted from gcc/testsuite/g++.dg/decorators/neg-templates.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass -Xclang -ftoken-reflections -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// X2 decorators round 2 — errors for function templates and for decorators that throw.  Decorators after the template-head run on each specialization that is used, for their effects; the tests of transformed forms (a specialization replaced by what its decorators declare) are in neg-templates-needs-remove.C.

#include <meta>

using result = std::meta::decorator_result;

// Asks for the return type of what it decorates.
consteval result asks_return(std::meta::info f) {
  (void) return_type_of(f);
  return std::meta::keep();
}

// A decorator before the template-head gets the template itself, which has
// no return type.
@asks_return template <class T> T whole(T x) { return x; }   // expected-error {{uncaught exception}}

// After the template-head: each specialization that is used, which has one.
template <class T>
@asks_return T fine(T x) { return x; }
int d = fine(3);

// Member templates (round 3, exit-member-template.C).
struct S {
  template <class T>
  @asks_return T member(T x) { return x; }
};
int e = S{}.member(4);

// add_members on a specialization of a function template: reported at the
// decorator when the specialization is used.
consteval result members(std::meta::info) { return std::meta::add_members(^^{ int y; }); }
template <class T>
@members T used(T x) { return x; }              // expected-error {{'add_members' applies to the definition of a class}}
int f = used(5);

// A metafunction that throws: reported at the decorator.
consteval void refuse_fin(std::meta::info) { throw "refused"; }
consteval std::meta::decorator_result refuse(std::meta::info) { return std::meta::on_finalize(^^refuse_fin); }
@refuse int refused_variable = 1;               // expected-error {{uncaught exception}}
