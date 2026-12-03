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
[[=std::meta::macro_expr(^^cast_impl<T>)]] decltype(auto) cast_to(auto&&) = default;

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
[[=std::meta::macro_expr(^^size_impl<T>)]] decltype(auto) size_of_arg(T) = default;
static_assert(size_of_arg!('c') == 1);
static_assert(size_of_arg!(1LL) == sizeof(long long));
// Explicit and deduced together.
template <class To, class From>
consteval auto conv_impl(seq, seq args) -> seq {
  return ^^{ (sizeof(\(^^From)) * 100 + sizeof(\(^^To)) + 0 * (\(args))) };
}
template <class To, class From>
[[=std::meta::macro_expr(^^conv_impl<To, From>)]] decltype(auto) conv(From) = default;
static_assert(conv<char>!(1) == sizeof(int) * 100 + 1);

// A non-type and a template template parameter.
template <int N>
consteval auto add_impl(seq, seq args) -> seq { return ^^{ ((\(args)) + \(N)) }; }
template <int N>
[[=std::meta::macro_expr(^^add_impl<N>)]] decltype(auto) add(int) = default;
static_assert(add<40>!(2) == 42);
static_assert(add<(4 > 3)>!(2) == 3);

template <class T> struct Box { T v; };
template <template <class...> class C, class T>
constexpr C<T> make(T t) { return C<T>{t}; }
template <template <class...> class C>
consteval auto wrap_impl(seq, seq args) -> seq { return ^^{ ::make<\(^^C)>(\(args)) }; }
template <template <class...> class C, class T>
[[=std::meta::macro_expr(^^wrap_impl<C>)]] decltype(auto) wrap(T) = default;
static_assert(wrap<Box>!(5).v == 5);
static_assert(std::same_as<decltype(wrap<Box>!(5)), Box<int>>);

// Qualified names; members; the receiver form.
namespace lib {
  template <class T>
  [[=std::meta::macro_expr(^^cast_impl<T>)]] decltype(auto) cast(int) = default;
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
  [[=std::meta::macro_expr(^^member_impl<T>)]] friend decltype(auto) plus(const S&, int) = default;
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
[[=std::meta::macro_expr(^^free_impl<T>)]] decltype(auto) minus(const S&, int) = default;
static_assert(s.minus<long>!(2) == 38L);
static_assert(std::same_as<decltype(s.minus<short>!(2)), short>);
constexpr long e0 = minus<long>!(s, 2);                 // plain form: this impl needs the receiver

// In a template: template arguments that depend on its parameters.
template <class T, int N>
constexpr auto in_template(int x) {
  return cast_to<T>!(add<N>!(x));
}
static_assert(in_template<long, 2>(40) == 42L);
static_assert(std::same_as<decltype(in_template<char, 1>(1)), char>);
template <class T>
constexpr auto dependent_object(const T& t) { return t.template plus<long>!(1) + t.template minus<long>!(1); }
static_assert(dependent_object(s) == 41 + 39);

// Errors.
consteval auto raw(seq, seq) -> seq { return ^^{ 0 }; }
int e1 = raw<int>!();                           // not an expression macro
int e2 = cast_to!(1);                           // T cannot be deduced
int e3 = add<1, 2>!(1);                         // too many template arguments
int e4 = nothing<int>!(1);                      // not declared

// expected-note@-20 {{in expansion of macro 'minus'}}
// expected-error-re@-27 {{expected primary-expression before '{{.}}' token}}
// expected-error-re@-7 {{expected '{{.}}' after template-argument-list}}
// expected-error-re@-7 {{no matching function for call to 'cast_to{{.}}int{{.}}'}}
// expected-error-re@-7 {{no matching function for call to 'add<1, 2>{{.}}int{{.}}'}}
// expected-error-re@-8 {{wrong number of template arguments {{.}}2, should be 1{{.}}}}
// expected-error@-8 {{macro 'nothing' has not been declared}}
