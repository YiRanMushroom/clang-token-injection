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
// Copied from bloomberg/clang-p2996@562409c7942 (libcxx/test/std/experimental/reflection/p2996-ex-list-of-types-to-list-of-sizes.pass.cpp) for R4:
// only the directives below are ours. Compile-time checks only (-fsyntax-only);
// main() is not run.
// XFAIL: *
// R4 (fork deviation): std::ranges::transform without <algorithm> (libc++ transitive include)
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -fexperimental-new-constant-interpreter -fsyntax-only \
// RUN:   -Wno-inconsistent-missing-override -Xclang -verify %s
// expected-no-diagnostics


// <experimental/reflection>
//
// [reflection]

#include <meta>

#include <array>
#include <ranges>


int main() {
  constexpr std::array types = {^^int, ^^float, ^^double};

  // https://bugs.llvm.org/show_bug.cgi?id=25627
  constexpr std::array sizes = [=]{
    std::array<std::size_t, types.size()> r;
    std::ranges::transform(types, r.begin(), std::meta::size_of);
    return r;
  }();

  static_assert(sizes[0] == sizeof(int));
  static_assert(sizes[1] == sizeof(float));
  static_assert(sizes[2] == sizeof(double));
}
