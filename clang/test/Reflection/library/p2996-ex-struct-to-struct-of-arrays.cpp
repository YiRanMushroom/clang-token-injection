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
// Copied from bloomberg/clang-p2996@562409c7942 (libcxx/test/std/experimental/reflection/p2996-ex-struct-to-struct-of-arrays.pass.cpp) for R4:
// only the directives below are ours. Compile-time checks only (-fsyntax-only);
// main() is not run.
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -fexperimental-new-constant-interpreter -fsyntax-only \
// RUN:   -Xclang -verify %s
// expected-no-diagnostics


// <experimental/reflection>
//
// [reflection]
//

#include <meta>

#include <array>
#include <print>


template <typename T, size_t N>
struct struct_of_arrays_impl {
  struct impl;

  consteval {
    constexpr auto ctx = std::meta::access_context::current();
    std::vector<std::meta::info> old_members = nonstatic_data_members_of(^^T,
                                                                         ctx);
    std::vector<std::meta::info> new_members = {};
    for (std::meta::info member : old_members) {
        auto array_type = substitute(^^std::array, {
            type_of(member),
            std::meta::reflect_constant(N),
        });
        auto mem_descr = data_member_spec(array_type, {.name = identifier_of(member)});
        new_members.push_back(mem_descr);
    }

    define_aggregate(^^impl, new_members);
  }
};

template <typename T, size_t N>
using struct_of_arrays = struct_of_arrays_impl<T, N>::impl;

struct point {
  float x;
  float y;
  float z;
};

int main() {
  using points = struct_of_arrays<point, 3>;

  points pts = {{1, 1, 1}, {2, 2, 2}, {1, 2, 3}};

  // R4: run-time check of the fork, not run: grep "Pts\[z\]: 1, 2, 3" %t.stdout
  std::println("Pts[z]: {}, {}, {}", pts.z[0], pts.z[1], pts.z[2]);
}
