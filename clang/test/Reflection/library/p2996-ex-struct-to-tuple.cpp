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
// Copied from bloomberg/clang-p2996@562409c7942 (libcxx/test/std/experimental/reflection/p2996-ex-struct-to-tuple.pass.cpp) for R4:
// only the directives below are ours. Compile-time checks only (-fsyntax-only);
// main() is not run.
// XFAIL: *
// R4 (R2B (type/namespace/template splices, w2)): using T = [: r :]
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -fexperimental-new-constant-interpreter -fsyntax-only \
// RUN:   -Wno-inconsistent-missing-override -Xclang -verify %s
// expected-no-diagnostics


// <experimental/reflection>
//
// [reflection]
//

#include <meta>

#include <array>
#include <print>
#include <ranges>
#include <tuple>


consteval auto struct_to_tuple_type(std::meta::info type) -> std::meta::info {
  constexpr auto remove_cvref = [](std::meta::info r) consteval {
    return substitute(^^std::remove_cvref_t, {r});
  };

  constexpr auto ctx = std::meta::access_context::current();
  return substitute(^^std::tuple,
                    nonstatic_data_members_of(type, ctx)
                    | std::views::transform(std::meta::type_of)
                    | std::views::transform(remove_cvref)
                    | std::ranges::to<std::vector>());
}

template <typename To, typename From, std::meta::info... members>
constexpr auto struct_to_tuple_helper(From const& from) -> To {
  return To(from.[:members:]...);
}

template<typename From>
consteval auto get_struct_to_tuple_helper() {
  using To = [: struct_to_tuple_type(^^From) :];

  std::vector args = {^^To, ^^From};
  constexpr auto ctx = std::meta::access_context::current();
  for (auto mem : nonstatic_data_members_of(^^From, ctx)) {
    args.push_back(reflect_constant(mem));
  }

  return extract<To(*)(From const&)>(substitute(^^struct_to_tuple_helper,
                                                args));
}

template <typename From>
constexpr auto struct_to_tuple(From const& from) {
  return get_struct_to_tuple_helper<From>()(from);
}

struct S { bool i; int j; int k; };

int main() {
  {
    constexpr S s = {true, 55, 66};
    constexpr auto t = struct_to_tuple(s);
    std::println("({}, {}, {})", get<0>(t), get<1>(t), get<2>(t));
  }

  {
    auto t = struct_to_tuple<S>({false, 11, 22});
    std::println("({}, {}, {})", get<0>(t), get<1>(t), get<2>(t));
  }
}
