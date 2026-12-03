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
// Copied from bloomberg/clang-p2996@562409c7942 (libcxx/test/std/experimental/reflection/p3385-function-attributes.pass.cpp) for R4:
// only the directives below are ours. Compile-time checks only (-fsyntax-only);
// main() is not run.
// XFAIL: *
// R4 (out of scope): P3385 (attribute reflection)
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -fexperimental-new-constant-interpreter -fsyntax-only \
// RUN:   -Xclang -verify %s
// expected-no-diagnostics


// <experimental/reflection>
//
// [reflection]

#include <meta> // R4: was <experimental/meta>

[[nodiscard]] int func();

consteval bool testAttributesOfFunc() {
  static_assert(attributes_of(^^func).size() == 1);
  static_assert(attribute_token_of(attributes_of(^^func)[0]) == "nodiscard");
  static_assert(attributes_of(^^func)[0] == ^^[[nodiscard]]);
  return true;
}

int main()
{
    static_assert(testAttributesOfFunc());
}
