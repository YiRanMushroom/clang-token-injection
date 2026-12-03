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
// Copied from bloomberg/clang-p2996@562409c7942 (libcxx/test/std/experimental/reflection/p2996-ex-named-tuple.pass.cpp) for R4:
// only the directives below are ours. Compile-time checks only (-fsyntax-only);
// main() is not run.
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -fexperimental-new-constant-interpreter -fsyntax-only \
// RUN:   -Wno-inconsistent-missing-override -Xclang -verify %s
// expected-no-diagnostics


// <experimental/reflection>
//
// [reflection]
//

#include <meta>

#include <algorithm>
#include <string_view>


template <size_t N>
struct fixed_string {
  char data[N];

  constexpr fixed_string(char const (&s)[N]) {
    std::copy(s, s+N, data);
  }

  constexpr auto view() const -> std::string_view { return data; }
};

template <size_t N>
fixed_string(const char (&s)[N]) -> fixed_string<N>;

template <class T, fixed_string Name>
struct pair {
  static constexpr auto name() -> std::string_view { return Name.view(); }
  using type = T;
};

template <class... Tags>
consteval auto make_named_tuple(std::meta::info type, Tags... tags) {
  std::vector<std::meta::info> nsdms;
  auto f = [&]<class Tag>(Tag){
    nsdms.push_back(data_member_spec(dealias(^^typename Tag::type),
                                     {.name=Tag::name()}));
  };
  (f(tags), ...);
  return define_aggregate(type, nsdms);
}

struct R;
consteval {
  make_named_tuple(^^R, pair<int, "x">{}, pair<double, "y">{});
}

constexpr auto ctx = std::meta::access_context::current();
static_assert(type_of(nonstatic_data_members_of(^^R, ctx)[0]) == ^^int);
static_assert(type_of(nonstatic_data_members_of(^^R, ctx)[1]) == ^^double);

int main() {
  [[maybe_unused]] auto r = R{.x=1, .y=2.0};
}
