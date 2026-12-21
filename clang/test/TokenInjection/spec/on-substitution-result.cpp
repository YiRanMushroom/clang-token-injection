// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -fsyntax-only -Xclang -verify %s

// Spec 12.3: an on_substitution function returns nothing or a
// decorator_result. What it queues takes effect when the specialization is
// formed; its result is applied when the specialization is instantiated, as
// the result of an on_instantiation function is.
#include <meta>
using namespace std::meta;

consteval decorator_result tag(info spec) {
  queue_injection(^^{ template <> constexpr bool formed<\(spec)> = true; });
  return add_members(^^{ static constexpr int tagged = 1; });
}
consteval decorator_result hooks(info) { return on_substitution(^^tag); }

template <class T> constexpr bool formed = false;
@hooks template <class T> struct Box { T v; };
Box<long> *p;                                  // formed, not instantiated
static_assert(formed<Box<long>>);
template <class C> constexpr bool has_tag = requires { C::tagged; };
static_assert(has_tag<Box<long>>);             // instantiated: the result applied
static_assert(Box<int>::tagged == 1);

// A function template: the result's define_outside is applied when the
// specialization is instantiated.
consteval decorator_result after(info) {
  return define_outside(^^{ constexpr int after_twice = 2; });
}
consteval decorator_result fhooks(info) { return on_substitution(^^after); }
@fhooks template <class T> constexpr T twice(T t) { return 2 * t; }
static_assert(twice(3) == 6);
static_assert(after_twice == 2);

// Any other return type is an error.
consteval int bad(info) { return 0; }
consteval decorator_result bad_hooks(info) { return on_substitution(^^bad); }
@bad_hooks template <class T> struct Bad { }; // expected-error {{an 'on_substitution' function must return 'void' or 'decorator_result', not 'int'}}

// An alias template: its specialization is the class specialization it names.
consteval decorator_result alias_hooks(info) { return on_substitution(^^tag); }
template <class T> struct Box2 { T v; };
@alias_hooks template <class T> using Alias = Box2<T>;
static_assert(Alias<char>::tagged == 1 && Box2<char>::tagged == 1);
@alias_hooks template <class T> using Same = T;
Same<int> si = 0; // expected-error {{the result of an 'on_substitution' function for an alias template that does not name a class template specialization is not implemented yet}}
