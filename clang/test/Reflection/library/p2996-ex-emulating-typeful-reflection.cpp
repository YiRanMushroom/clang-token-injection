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
// Copied from bloomberg/clang-p2996@562409c7942 (libcxx/test/std/experimental/reflection/p2996-ex-emulating-typeful-reflection.pass.cpp) for R4:
// only the directives below are ours. Compile-time checks only (-fsyntax-only);
// main() is not run.
// XFAIL: *
// R4 (out of scope): reflect_invoke (fork extension, not in P2996R13)
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -fexperimental-new-constant-interpreter -fsyntax-only \
// RUN:   -Xclang -verify %s
// expected-no-diagnostics


// <experimental/reflection>
//
// [reflection]
//

#include <meta>

#include <algorithm>
#include <array>
#include <print>
#include <ranges>
#include <string_view>


// Represents a 'std::meta::info' constrained by a predicate.
template <std::meta::info Pred>
  requires (^^decltype([:Pred:](^^int)) == ^^bool)
struct metatype {
  std::meta::info value;

  // Construction is ill-formed unless predicate is satisfied.
  consteval metatype(std::meta::info r) : value(r) {
    if (![:Pred:](r))
      throw "Reflection is not a member of this metatype";
  }

  // Cast to 'std::meta::info' allows values of this type to be spliced.
  consteval operator std::meta::info() const { return value; }

  static consteval bool check(std::meta::info r) { return [:Pred:](r); }
};

// Type representing a "failure to match" any known metatypes.
struct unmatched {
  consteval unmatched(std::meta::info) {}
  static consteval bool check(std::meta::info) { return true; }
};

// Returns the given reflection "enriched" with a more descriptive type.
template <typename... Choices>
consteval std::meta::info enrich(std::meta::info r) {
  // Because we control the type, we know that the constructor taking info is
  // the first constructor. The copy/move constructors are added at the }, so
  // will be the last ones in the list.
  std::array ctors = {
      (members_of(^^Choices, std::meta::access_context::current()) |
           std::views::filter(std::meta::is_constructor) |
           std::views::filter(std::meta::is_user_provided)).front()...,
      (members_of(^^unmatched, std::meta::access_context::current()) |
           std::views::filter(std::meta::is_constructor) |
           std::views::filter(std::meta::is_user_provided)).front()
  };
  std::array checks = {^^Choices::check..., ^^unmatched::check};

  for (auto [check, ctor] : std::views::zip(checks, ctors))
    if (extract<bool>(reflect_invoke(check, {reflect_constant(r)})))
      return reflect_invoke(ctor, {reflect_constant(r)});

  std::unreachable();
}

using type_t = metatype<^^std::meta::is_type>;
using template_t = metatype<^^std::meta::is_template>;

// Example of a function overloaded for different "types" of reflections.
void PrintKind(type_t) { std::println("type"); }
void PrintKind(template_t) { std::println("template"); }
void PrintKind(unmatched) { std::println("unknown kind"); }

int main() {
  // Classifies any reflection as one of: Type, Template, or Unmatched.
  auto enrich = [](std::meta::info r) {
    return ::enrich<type_t, template_t>(r);
  };

  // Demonstration of using 'enrich' to select an overload.
  PrintKind([:enrich(^^metatype):]);                    // "template"
  PrintKind([:enrich(^^type_t):]);                      // "type"
  PrintKind([:enrich(std::meta::reflect_constant(3)):]);  // "unknown kind"
}
