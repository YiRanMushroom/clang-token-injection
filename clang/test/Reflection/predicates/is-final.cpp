//===----------------------------------------------------------------------===//
//
// Copyright 2025 Bloomberg Finance L.P.
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

// <experimental/reflection>
//
// [reflection]

// RUN: %clang_cc1 -std=c++26 -freflection -fsyntax-only -verify %s -fexperimental-new-constant-interpreter
// expected-no-diagnostics

// G2 predicates. Adapted from bloomberg/clang-p2996, branch p2996, commit
// 562409c7942, libcxx/test/std/experimental/reflection/is-final.cpp: the
// declarations and assertions that use only predicates; those that need
// metafunctions of other groups (members_of, type_of, reflect_constant,
// substitute, is_complete_type, ...) or the standard library are left out
// until R4 ports the whole test with libc++.

#include <meta>

using namespace std::meta;

struct A {
  virtual void foo();

  virtual void bar() final;

  virtual ~A() = default;
};

struct B final : A {
  void foo() override;

  ~B() final = default;
};

struct C : A {
  void foo() final;
};

static_assert (!std::meta::is_final (^^A));
static_assert (std::meta::is_final (^^B));
static_assert (!std::meta::is_final (^^C));

static_assert (!std::meta::is_final (^^A::foo));
static_assert (!std::meta::is_final (^^B::foo));
static_assert (std::meta::is_final (^^C::foo));

static_assert (std::meta::is_final (^^A::bar));
static_assert (std::meta::is_final (^^B::bar));
static_assert (std::meta::is_final (^^C::bar));

// FIXME: R1-DTOR-OPERAND: ^^A::~A is parsed as taking the address of a
// destructor.
// static_assert (!std::meta::is_final (^^A::~A));
// static_assert (std::meta::is_final (^^B::~B));
// static_assert (!std::meta::is_final (^^C::~C));

A a;
B b;
C c;

static_assert (!std::meta::is_final (^^::));
static_assert (!std::meta::is_final (^^a));
static_assert (!std::meta::is_final (^^b));
static_assert (!std::meta::is_final (^^c));

