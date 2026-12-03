//===----------------------------------------------------------------------===//
//
// Copyright 2024 Bloomberg Finance L.P.
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// RUN: %clang_cc1 -std=c++26 -freflection -fsyntax-only -verify %s -fexperimental-new-constant-interpreter
//
// Type splices (R2B-TYPE). Adapted from bloomberg/clang-p2996 as rebased by
// Barry Revzin (brevzin/llvm-project@954c3dae,
// clang/test/Reflection/splice-types.cpp): the parts with splices in
// nested-name-specifiers ([:r:]::name, R2B-NNS) and using-enum are left out;
// the type-only contexts, dependent splices, template specializations, CTAD
// and the diagnostics follow the GCC fork.

using info = decltype(^^int);

template <typename T1, typename T2>
constexpr bool is_same_v = false;
template <typename T1>
constexpr bool is_same_v<T1, T1> = true;
template <typename T1, typename T2>
concept same_as = is_same_v<T1, T2>;

template <bool B, class T = void> struct enable_if {};
template <class T> struct enable_if<true, T> { typedef T type; };
template <bool B, class T = void>
using enable_if_t = typename enable_if<B, T>::type;

namespace idempotency {
static_assert(is_same_v<typename [:^^int:], int>);
static_assert(is_same_v<typename [:^^const int:], const int>);
static_assert(!is_same_v<typename [:^^const int:], int>);
} // namespace idempotency

namespace aliases {
constexpr info r_int_alias = ^^int, r_const_int_alias = ^^const int;
using int_alias = [:r_int_alias:];
using const_int_alias = [:r_const_int_alias:];
static_assert(is_same_v<typename [:r_int_alias:], int>);
static_assert(is_same_v<typename [:r_int_alias:], int_alias>);
static_assert(is_same_v<typename [:r_const_int_alias:], const int>);
static_assert(is_same_v<typename [:r_const_int_alias:], const_int_alias>);
static_assert(!is_same_v<typename [:r_int_alias:],
                         typename [:r_const_int_alias:]>);
} // namespace aliases

namespace in_decls {
constexpr info r_const_int = ^^const int;
constexpr [:r_const_int:] x = 42;
static_assert(is_same_v<decltype(x), const int>);
static_assert(x == 42);
} // namespace in_decls

namespace in_fn_defs {
constexpr info r_int = ^^int;
constexpr info r_const_int = ^^const int;
consteval typename [:r_const_int:] incr(typename [:r_int:] p) {
  return p + 1;
}
static_assert(incr(14) == 15);

consteval auto decr(typename [:r_int:] p) -> [:r_const_int:] {
  return p - 1;
}
static_assert(decr(13) == 12);

void fn(typename [:r_int:]);
// A parameter of a function whose declarator-id is qualified is in a
// type-only context ([temp.res.general]/4; GCC rejects line 'void S::fn').
struct S {
  S([:r_int:]);
  void fn([:r_int:]);
  [:r_int:] m;
  static [:r_int:] sf();
};
void S::fn([:r_int:]) {}
static_assert(is_same_v<decltype(S::m), int>);
} // namespace in_fn_defs

// A namespace-scope declaration is a type-only context; a block-scope one and
// a parameter of a function whose name is not qualified are not (as GCC).
namespace contexts {
[:^^int:] gv = 1;
static_assert(is_same_v<decltype(gv), int>);
void f() {
  typename [:^^int:] a = 1;
  [:^^int:] b = 2; // expected-error {{cannot splice a type reflection as an expression}}
}
} // namespace contexts

namespace expressions {
constexpr info r = ^^int;
static_assert(typename [:r:](3) == 3);
static_assert(sizeof(typename [:r:]) == sizeof(int));
static_assert(is_same_v<decltype(static_cast<[:r:]>(2.5)), int>);
constexpr int g() { int *p = new [:r:](4); int v = *p; delete p; return v; }
static_assert(g() == 4);
} // namespace expressions

namespace specializations {
template <class T> struct C { T t; };
template <class T> using P = C<T> *;
static_assert(is_same_v<typename [:^^C:]<int>, C<int>>);
static_assert(is_same_v<typename [:^^P:]<int>, C<int> *>);
static_assert(typename [:^^C:]<int>{4}.t == 4);
using CI = [:^^C:]<char>;
static_assert(is_same_v<CI, C<char>>);
// Class template argument deduction.
constexpr typename [:^^C:] c{5};
static_assert(is_same_v<decltype(c), const C<int>>);
} // namespace specializations

namespace templates_in_namespaces {
namespace NS {
struct S { int a = 11; };
template <typename T> struct TCls { T t; };
} // namespace NS
static_assert(typename [:^^NS::S:]{}.a == 11);
static_assert(typename [:^^NS::TCls:]<int>{4}.t == 4);
} // namespace templates_in_namespaces

namespace dependent {
template <info R> struct X {
  [:R:] a;
  typename [:R:] b;
  using T = [:R:];
  void g([:R:]);
};
static_assert(is_same_v<X<^^int>::T, int>);
static_assert(is_same_v<decltype(X<^^char>::a), char>);

template <info R, class T> constexpr bool designates = is_same_v<typename [:R:], T>;
static_assert(designates<^^int, int>);
static_assert(!designates<^^int, long>);

template <class T> constexpr auto f() { typename [:^^T:] v{}; return v; }
static_assert(is_same_v<decltype(f<long>()), long>);

template <info R> constexpr auto spec() -> typename [:R:]<int> { return {7}; }
template <class T> struct C { T t; };
static_assert(spec<^^C>().t == 7);

// Two dependent splices with the same operand are the same type.
template <info R> void h(typename [:R:]);
template <info R> void h(typename [:R:]) {}
template void h<^^int>(int);
} // namespace dependent

namespace friend_declarations {
struct S;
template <info FriendCls> class T {
  static constexpr int value = 13;
  friend [:FriendCls:];
};
struct S {
  static constexpr auto value = T<^^S>::value;
};
static_assert(S::value == 13);
} // namespace friend_declarations

namespace base_class_specifiers {
struct B1 { static constexpr int value1 = 1; };
struct B2 { static constexpr int value2 = 2; };
struct B3 { static constexpr int value3 = 3; };
struct S : public [:^^B1:] {};
static_assert(S::value1 == 1);
template <info... Rs> struct T : [:Rs:]... {};
using A = T<^^B1, ^^B2, ^^B3>;
static_assert(A::value1 + A::value2 + A::value3 == 6);
} // namespace base_class_specifiers

namespace requires_clause {
struct Addable {
  friend Addable operator+(const Addable l, const Addable r) { return {}; }
};
struct NonAddable {};
template <typename T, typename = enable_if_t<is_same_v<float, T>>>
struct RequiresFloat {};
template <typename T, typename = enable_if_t<is_same_v<float, T>>>
using AliasFloat = T;

template <typename T> constexpr auto type = requires { typename [:^^T:]; };
template <typename T>
constexpr auto type_class_is_float =
    requires { typename RequiresFloat<typename [:^^T:]>; };
template <typename T>
constexpr auto type_alias_is_float =
    requires { typename AliasFloat<typename [:^^T:]>; };
static_assert(type<int>);
static_assert(type_class_is_float<float>);
static_assert(!type_class_is_float<int>);
static_assert(type_alias_is_float<float>);
static_assert(!type_alias_is_float<int>);

template <typename T>
constexpr auto compound_returns_addable =
    requires { { typename [:^^T:]() } -> same_as<Addable>; };
template <typename T>
constexpr auto compound_returns_addable2 =
    requires { { T() } -> same_as<typename [:^^Addable:]>; };
static_assert(compound_returns_addable<Addable>);
static_assert(!compound_returns_addable<NonAddable>);
static_assert(compound_returns_addable2<Addable>);
static_assert(!compound_returns_addable2<NonAddable>);

template <typename T>
constexpr auto nested_addable =
    requires { requires same_as<T, typename [:^^Addable:]>; };
static_assert(nested_addable<Addable>);
static_assert(!nested_addable<NonAddable>);
} // namespace requires_clause

namespace errors {
int x;
template <class T> struct C {};
template <template <class> class> struct TT {};
template <int> struct V {};
typename [:^^x:] e1; // expected-error {{cannot splice a declaration reflection as a type}}
typename [:^^int:]<int> e2; // expected-error {{splice with template arguments must designate}}
C<[:^^int:]> e3; // expected-error {{unparenthesized splice expression cannot be used as a template argument}}
constexpr int k = 3;
V<[:^^k:]> e4; // expected-error {{unparenthesized splice expression cannot be used as a template argument}}
V<([:^^k:])> ok4;
template <info R> void f(V<[:R:]>); // expected-error {{unparenthesized splice expression cannot be used as a template argument}}
} // namespace errors

namespace operand_full_expression {
// The operand is a full-expression: the temporary and the consteval
// conversion leave no cleanups in the function (as GCC; GCC test init1).
struct X {
  consteval operator decltype(^^int)() const { return ^^int; }
};
void h() {
  typename [: X{} :] j = 0;
  (void)j;
}
template <class T> void ht() { typename [: T{} :] j = 0; (void)j; }
template void ht<X>();
} // namespace operand_full_expression

namespace typename_base_using_enum {
// A splice-type-specifier may be written with typename in a base-specifier
// and may be a using-enum-declarator, as GCC (GCC tests pr122634-1, type5).
struct A { int a; };
struct C : typename [: ^^A :] {};
struct G : public typename [: ^^A :] {};
static_assert(__is_base_of(A, C) && __is_base_of(A, G));
enum class Enum { X, Y };
struct S0 { using enum [:^^Enum:]; };
static_assert(S0::X == Enum::X);
template <class T> struct S { using enum typename [:^^Enum:]; };
static_assert(S<int>::Y == Enum::Y);
} // namespace typename_base_using_enum

namespace typename_base_qualified {
// Only a plain splice-type-specifier may take typename in a base-specifier;
// a name qualified by a splice may not, as GCC (GCC test pr122634-2).
namespace N { struct A {}; }
struct B : typename [: ^^N :]::A {}; // expected-error {{'typename' is redundant; base classes are implicitly types}}
template <auto I> struct D : typename [: I :]::A {}; // expected-error {{'typename' is redundant; base classes are implicitly types}}
} // namespace typename_base_qualified
