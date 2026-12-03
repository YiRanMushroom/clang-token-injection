//===----------------------------------------------------------------------===//
//
// Copyright 2025 Bloomberg Finance L.P.
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Copied from bloomberg/clang-p2996@562409c7942 (libcxx/test/std/experimental/reflection/anon-union.pass.cpp) for R4:
// only the directives below are ours. Compile-time checks only (-fsyntax-only);
// main() is not run.
// RUN: %clang_cc1 -std=c++26 -freflection -fexperimental-new-constant-interpreter -fsyntax-only -verify %s
// RUN: %if cxx-stdlib %{ %clang %{cxx-stdlib} -std=c++26 -freflection -fexperimental-new-constant-interpreter -fsyntax-only \
// RUN:   -Xclang -verify %s %}
// expected-no-diagnostics


// <experimental/reflection>
//
// [reflection]

struct foo {
  int i;
  union {
    int a;
    long b;
  };
};

constexpr foo bar { .i = 11, .a = 1 };
static_assert(bar.[:^^foo::a:] == 1);
static_assert(bar.*&[:^^foo::a:] == 1);

int main() {
  return 0;
}
