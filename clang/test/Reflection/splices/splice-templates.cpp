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
// expected-no-diagnostics
//
// Template splices in expressions (R2A): 'template [: r :]<args>' for
// function, variable and concept templates, also as members. Adapted from the
// expression half of bloomberg/clang-p2996@562409c79426
// (clang/test/Reflection/splice-templates.cpp); the type and
// nested-name-specifier splices are R2B.

using info = decltype(^^int);

namespace idempotency {
template <typename T> void TFn() {}
template <typename T> static constexpr int TVar = 0;
struct S {
  template <typename T> void TFn();
  template <typename T> static constexpr int TMemVar = 0;
};

static_assert(&template [:^^TFn:]<int> == &TFn<int>);
static_assert(&template [:^^TVar:]<int> == &TVar<int>);
static_assert(&template [:^^S::TFn:]<int> == &S::TFn<int>);
static_assert(&template [:^^S::TMemVar:]<int> == &S::TMemVar<int>);
} // namespace idempotency

namespace non_dependent {
template <typename T> struct TCls {
  T value;
  static constexpr T zero = 0;
  using type = T;
  template <typename U> constexpr U tmemfn(U v) const { return v; }
  template <typename U> static constexpr int tsmem = 13;
};

template <typename T> consteval int TFn(T value) { return value; }
template <int Value> constexpr int TVar = Value;
template <int Value> concept IsOdd = requires { requires Value % 2 == 1; };

constexpr TCls<int> obj1 = {1};

static_assert(template [:^^TFn:]<char>('a') == 'a');
static_assert(template [:^^TFn:]<>('b') == 'b');
static_assert(template [:^^TFn:]('c') == 'c');
static_assert(template [:^^TVar:]<41> == 41);

static_assert(template [:^^IsOdd:]<13>);
static_assert(!template [:^^IsOdd:]<10>);

static_assert(obj1.template [:^^TCls<int>::tmemfn:]<int>(4) == 4);
static_assert(obj1.template [:^^TCls<int>::tmemfn:]<>(3) == 3);
static_assert(obj1.template [:^^TCls<int>::tmemfn:](2) == 2);
static_assert(((&obj1)->*(&template [:^^TCls<int>::tmemfn:]<int>))(1) == 1);

static_assert(template [:^^TCls<int>::tsmem:]<int> == 13);
static_assert(obj1.template [:^^TCls<int>::tsmem:]<int> == 13);
static_assert((&obj1)->template [:^^TCls<int>::tsmem:]<int> == 13);
} // namespace non_dependent

namespace dependent {
template <info R> consteval int DepTFnFn(int value) {
  return template [:R:]<int>(value) + template [:R:]<>(value) +
         template [:R:](value);
}
template <info R, int Value> consteval int DepTVarFn() {
  return template [:R:]<Value>;
}
template <info R> consteval bool DepConceptFn() { return template [:R:]<13>; }
template <info R>
consteval int DepTMemFn(const non_dependent::TCls<int> &self, int v) {
  return self.template [:R:]<int>(v) + self.template [:R:]<>(v) +
         self.template [:R:](v);
}
// Dependent template arguments with a non-dependent operand.
template <typename T> consteval int DepArgs(T v) {
  return template [:^^non_dependent::TFn:]<T>(v);
}

static_assert(DepTFnFn<^^non_dependent::TFn>(3) == 9);
static_assert(DepTVarFn<^^non_dependent::TVar, 15>() == 15);
static_assert(DepConceptFn<^^non_dependent::IsOdd>());
static_assert(DepArgs(7) == 7);

constexpr non_dependent::TCls<int> obj1 = {1};
static_assert(DepTMemFn<^^non_dependent::TCls<int>::tmemfn>(obj1, 4) == 12);
} // namespace dependent

namespace less_than_operator_ambiguity {
constexpr int x = 3;
static_assert([:^^x:] < 5); // Without 'template', '<' is an operator.
} // namespace less_than_operator_ambiguity
