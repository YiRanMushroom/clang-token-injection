// recon/spec/behavior.md 12.5, example 1: an explicit specialization runs only the decorators written on it.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify %s

// expected-no-diagnostics
#include <meta>
using namespace std::meta;

// d: on a class adds  d_runs  (running twice on one class would declare it twice); on anything else annotates.
consteval decorator_result d(info e) {
  if (is_type(e))
    return add_members(^^{ static constexpr int d_runs = 1; });
  annotate(e, reflect_constant(1));
  return keep();
}

// 12.1 and 12.4
template <class T> @d struct Box2 { T v; };
template <class T> struct E {
  @d int m();
  @d struct In { };
};

template <> @d struct Box2<char> { };        // only d, as on an ordinary class
template <> int E<char>::m();                // an explicit specialization of a member: the same

// Box2<char>: the d written on it ran, once; the template's d did not.
static_assert(Box2<char>::d_runs == 1);
static_assert(nonstatic_data_members_of(^^Box2<char>, access_context::unchecked()).size() == 0);
// E<char>::m: no decorator is written on it, so none ran; on E<int>::m the template's d runs.
static_assert(annotations_of(^^E<char>::m).size() == 0);
static_assert(annotations_of(^^E<int>::m).size() == 1);
