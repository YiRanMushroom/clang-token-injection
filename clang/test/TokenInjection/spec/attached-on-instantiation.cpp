// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -fsyntax-only -Xclang -verify %s
// expected-no-diagnostics

// Spec 15.3: a function attached to a template with queue_meta_function runs
// for each specialization as one the template's own decorator attaches:
// on_instantiation runs while the specialization is open and may add data
// members and constructors. A specialization instantiated before the call
// does not get it.
#include <meta>
using namespace std::meta;

consteval decorator_result work(info spec) {
  return add_members(^^{ int extra = 7; \(id(identifier_of(template_of(spec))))(int, int) { } });
}
consteval decorator_result per_specialization(info) {
  return on_instantiation(^^work);
}

// From a block inside the template.
template <class T> struct Box {
  consteval { queue_meta_function(access_context::current().scope(), ^^per_specialization); }
  T v;
  Box() = default;
};
Box<int> b(1, 2);
static_assert(sizeof(Box<int>) == 2 * sizeof(int));

// From a bracketed block inside the template.
template <class T> struct Box2 {
  (consteval { queue_meta_function(access_context::current().scope(), ^^per_specialization); })
  T v;
  Box2() = default;
};
Box2<long> b2(1, 2);
static_assert(sizeof(Box2<long>) == sizeof(long) + sizeof(long));

// From a block after the template's definition; Box3<char> was instantiated
// before the call, so the function did not run for it.
template <class T> struct Box3 {
  T v;
  Box3() = default;
};
Box3<char> early;
consteval { queue_meta_function(^^Box3, ^^per_specialization); }
Box3<int> b3(1, 2);
static_assert(sizeof(Box3<int>) == 2 * sizeof(int));
template <class C> constexpr bool has_extra = requires(C c) { c.extra; };
static_assert(has_extra<Box3<int>> && !has_extra<Box3<char>>);
static_assert(sizeof(Box3<char>) == 1);
