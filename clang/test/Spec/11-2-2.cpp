// recon/spec/behavior.md 11.2, example 2: annotations and hooks go over to the new entity; later decorators run on it.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify %s

// expected-no-diagnostics
#include <meta>
#include <type_traits>
using namespace std::meta;

// 11.1
consteval decorator_result empty(info c) {
  return replace(^^{ struct \(id(identifier_of(c))) { }; });
}
// 8.1
consteval decorator_result count(info c) {
  int n = nonstatic_data_members_of(c, access_context::unchecked()).size();
  return add_members(^^{ static constexpr int n = \(reflect_constant(n)); });
}
// log_it: declares, after the class it runs on, what it saw. Running twice would declare these twice.
consteval decorator_result log_it(info c) {
  int fields = nonstatic_data_members_of(c, access_context::unchecked()).size();
  int notes = annotations_of(c).size();
  return define_outside(^^{
    using Logged = \(c);
    constexpr int logged_fields = \(reflect_constant(fields));
    constexpr int logged_annotations = \(reflect_constant(notes));
  });
}

consteval decorator_result note(info c) { annotate(c, reflect_constant(1)); return on_finalize(^^log_it); }

@note @empty @count struct D { int a, b; };
// note:   D gets the annotation 1 and a finalize hook
// empty:  D is replaced by  struct D { };   the annotation and the hook go over
// count:  runs on the new D and sees no data members
// at the end log_it runs once, on the new D

// empty: D is replaced by struct D { }; the annotation goes over
static_assert(nonstatic_data_members_of(^^D, access_context::unchecked()).size() == 0);
template <class T> constexpr bool has_a_or_b = requires { &T::a; } || requires { &T::b; };
static_assert(!has_a_or_b<D>);
static_assert(annotations_of(^^D).size() == 1);
static_assert(extract<int>(annotations_of(^^D)[0]) == 1);
// count: runs on the new D and sees no data members
static_assert(D::n == 0);
// log_it runs once, on the new D
static_assert(std::is_same_v<Logged, D>);
static_assert(logged_fields == 0 && logged_annotations == 1);
