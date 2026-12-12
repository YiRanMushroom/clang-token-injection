// recon/spec/behavior.md 12.1, example 1: before the template-head a decorator runs once on the template, after it on every specialization.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify %s

// expected-no-diagnostics
#include <meta>
using namespace std::meta;

// d: adds a member that tells what it ran on. Running twice on one entity would declare the member twice.
consteval decorator_result d(info e) {
  if (is_template(e))
    return add_members(^^{ static constexpr int on_template = 1; });
  return add_members(^^{ static constexpr info on_specialization = \(reflect_constant(e)); });
}

@d template <class T> struct Box { T v; };    // before: d runs once, on the template
template <class T> @d struct Box2 { T v; };   // after:  d runs on every specialization

template <class T> constexpr bool has_on_template = requires { T::on_template; };
template <class T> constexpr bool has_on_specialization = requires { T::on_specialization; };

// before: once, on the template; not again for a specialization
static_assert(has_on_template<Box<int>> && !has_on_specialization<Box<int>>);
static_assert(has_on_template<Box<char>> && !has_on_specialization<Box<char>>);
// after: on every specialization, not on the template
static_assert(!has_on_template<Box2<int>> && Box2<int>::on_specialization == ^^Box2<int>);
static_assert(!has_on_template<Box2<char>> && Box2<char>::on_specialization == ^^Box2<char>);
