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
// Copied from bloomberg/clang-p2996@562409c7942 (libcxx/test/std/experimental/reflection/annotations-regression.verify.cpp) for R4:
// only the directives below are ours. Compile-time checks only (-fsyntax-only);
// main() is not run.
// XFAIL: *
// R4 (fork deviation): fork's diagnostics (an extra 'attribute list cannot appear here' on an annotated defining-type-id)
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -fexperimental-new-constant-interpreter -fsyntax-only \
// RUN:   -Xclang -verify %s

// <experimental/reflection>
//
// [reflection]

#include <meta>

                  // ========================================
                  // bb_clang_p2996_issue_241_regression_test
                  // ========================================

namespace bb_clang_p2996_issue_241_regression_test {
using F1 [[=1]] = int ;
static_assert(std::meta::annotations_of(^^F1).size() == 1);

using [[=1]] F2 = int ;  // expected-error {{an attribute list cannot appear here}}
static_assert(std::meta::annotations_of(^^F2).size() == 1);

struct Bar {};
using F3 [[=1]] = [[=2]] Bar ;  // expected-error {{annotations are not permitted on defining-type-id}}
static_assert(std::meta::annotations_of(^^F3).size() == 1);
static_assert(std::meta::annotations_of(^^Bar).size() == 0);

using F4 = [[=1]] int ;  // expected-error {{annotations are not permitted on defining-type-id}} // expected-error {{an attribute list cannot appear here}}
static_assert(std::meta::annotations_of(^^F4).size() == 0);
using F5 = int [[=1]];  // expected-error {{annotations are not permitted on defining-type-id}}
static_assert(std::meta::annotations_of(^^F5).size() == 0);

}  // namespace bb_clang_p2996_issue_241_regression_test

int main() {}
