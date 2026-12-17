// Converted from gcc/testsuite/g++.dg/token-injection/macro-expr-template-id-basic.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fproc-macro -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// Project design (milestones-r1.md M8): `name<template-args>!(...)` — explicit template arguments on an expression macro call, and annotations that depend on the declaration's template parameters
//
// Overload resolution and template argument deduction select a
// specialization; the annotation is taken from the SELECTED SPECIALIZATION,
// with its template arguments substituted: `^^cast_impl<T>` becomes
// `^^cast_impl<long>`, and that impl is evaluated.
// Raw-token macros keep the simple-identifier restriction.

#include <concepts>
#include <meta>

using seq = std::meta::token_sequence;

// A type parameter, given explicitly.
template <class T>
consteval auto cast_impl(seq, seq args) -> seq {
  return ^^{ static_cast<\(^^T)>(\(args)) };
}
template <class T>
consteval cast_to!(auto&&) = cast_impl<T>;

static_assert(cast_to<long>!(1) == 1L);
static_assert(std::same_as<decltype(cast_to<long>!(1)), long>);
static_assert(std::same_as<decltype(cast_to<char>!(65)), char>);
static_assert(std::same_as<decltype(cast_to<const int*>!(nullptr)), const int*>);
// All three brackets.
static_assert(cast_to<long>![2] == 2L and cast_to<long>!{3} == 3L);
// Template arguments containing brackets and `>>`.
template <class> struct W { };
static_assert(std::same_as<decltype(cast_to<W<W<int>>>!(W<W<int>>{})), W<W<int>>>);
static_assert(std::same_as<decltype(cast_to<decltype((1 > 0) + 1L)>!(0)), long>);

// A deduced parameter in the annotation.
template <class T>
consteval auto size_impl(seq, seq) -> seq { return ^^{ sizeof(\(^^T)) }; }
template <class T>
consteval size_of_arg!(T) = size_impl<T>;
static_assert(size_of_arg!('c') == 1);
static_assert(size_of_arg!(1LL) == sizeof(long long));
// Explicit and deduced together.
template <class To, class From>
consteval auto conv_impl(seq, seq args) -> seq {
  return ^^{ (sizeof(\(^^From)) * 100 + sizeof(\(^^To)) + 0 * (\(args))) };
}
template <class To, class From>
consteval conv!(From) = conv_impl<To, From>;
static_assert(conv<char>!(1) == sizeof(int) * 100 + 1);

// A non-type and a template template parameter.
template <int N>
consteval auto add_impl(seq, seq args) -> seq { return ^^{ ((\(args)) + \(std::meta::reflect_constant(N))) }; }
template <int N>
consteval add!(int) = add_impl<N>;
static_assert(add<40>!(2) == 42);
static_assert(add<(4 > 3)>!(2) == 3);

template <class T> struct Box { T v; };
template <template <class...> class C, class T>
constexpr C<T> make(T t) { return C<T>{t}; }
template <template <class...> class C>
consteval auto wrap_impl(seq, seq args) -> seq { return ^^{ ::make<\(^^C)>(\(args)) }; }
template <template <class...> class C, class T>
consteval wrap!(T) = wrap_impl<C>;
static_assert(wrap<Box>!(5).v == 5);
static_assert(std::same_as<decltype(wrap<Box>!(5)), Box<int>>);

// Qualified names; members; the receiver form.
namespace lib {
  template <class T>
  consteval cast!(int) = cast_impl<T>;
}
static_assert(std::same_as<decltype(lib::cast<short>!(1)), short>);
static_assert(std::same_as<decltype(::cast_to<short>!(1)), short>);

consteval auto member_impl_helper(seq receiver, seq args) -> seq {
  return ^^{ ((\(receiver)).v + (\(args))) };
}
template <class T>
consteval auto member_impl(seq receiver, seq args) -> seq {
  return ^^{ static_cast<\(^^T)>(\(member_impl_helper(receiver, args))) };
}
struct S {
  int v;
  template <class T>
  friend consteval plus!(this const S&, int) = member_impl<T>;
};
constexpr S s{40};
static_assert(s.plus<long>!(2) == 42L);
static_assert(std::same_as<decltype(s.plus<long>!(2)), long>);
static_assert(std::same_as<decltype(s.template plus<char>!(2)), char>);
// No member of that name: the free templates, with the object first.
template <class T>
consteval auto free_impl(seq receiver, seq args) -> seq {
  return ^^{ static_cast<\(^^T)>((\(receiver)).v - (\(args))) };
}
template <class T>
consteval minus!(this const S&, int) = free_impl<T>;
static_assert(s.minus<long>!(2) == 38L);
static_assert(std::same_as<decltype(s.minus<short>!(2)), short>);
constexpr long e0 = minus<long>!(s, 2);                 // plain form: minus is declared with `this`

// In a template: template arguments that depend on its parameters, or a
// typed receiver that does, are ill-formed by default (restrictive 3a.5,
// P3294 bb3efe0).
template <class T, int N>
constexpr auto in_template(int x) {
  return cast_to<T>!(add<N>!(x)); // expected-error {{its template arguments depend on a template parameter}}
}
template <class T>
constexpr auto dependent_object(const T& t) { return t.template plus<long>!(1) + t.template minus<long>!(1); } // expected-error {{there is no macro 'plus!'}} expected-error {{choosing the macro needs a type that depends on a template parameter}}

// Errors.
consteval auto raw(seq, seq) -> seq { return ^^{ 0 }; } consteval raw!(...) = raw;
int e1 = raw<int>!();                           // not an expression macro
int e2 = cast_to!(1);                           // T cannot be deduced
int e3 = add<1, 2>!(1);                         // too many template arguments
int e4 = nothing<int>!(1);                      // not declared

// clang: Clang's wording; one error for add<1, 2>, the reason is a note.
// expected-error@103 {{'minus!' is declared only for calls with a receiver: write 'obj.minus!(...)'}}
// expected-error@117 {{no macro 'raw!' accepts the arguments}}
// expected-error@118 {{no macro 'cast_to!' accepts the arguments}}
// expected-error@119 {{no macro 'add!' accepts the arguments}}
// expected-error@120 {{there is no macro 'nothing!'}}
