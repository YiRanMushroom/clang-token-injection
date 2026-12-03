// Converted from gcc/testsuite/g++.dg/token-reflections/default-initializer.C by dg2lit.py
// XFAIL: *
// clang: needs the token reflection functions (T7-REC).
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -ftoken-reflections -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// project extension X1 — default_initializer_of(m): `= e' gives e; `{ ... }' gives the braces and all

#include <meta>
#include <string_view>
#include <utility>

#define SEVEN 7

struct S {
  int none;
  int eq = 1 + 2;
  int braced{3};
  int eq_braced = {4};
  int empty_braces{};
  int macro = SEVEN;
  std::string_view str = "ab" "cd";
  int uses_later = later * 2;        // complete-class context
  int bits : 4 = 5;
  int arr[2] = {1, 2};
  std::pair<int, int> tmpl = std::pair<int, int>(1, 2);
  int (*fp)(int) = [](int v) { return v + 1; };
  static constexpr int later = 21;
};

static_assert(!has_default_member_initializer(^^S::none));
static_assert(has_default_member_initializer(^^S::eq));
static_assert(default_initializer_of(^^S::eq) == ^^{ 1 + 2 });
static_assert(default_initializer_of(^^S::braced) == ^^{ {3} });
static_assert(default_initializer_of(^^S::braced) != ^^{ 3 });
static_assert(default_initializer_of(^^S::braced).size() == 3);       // `{', `3', `}'
// `= {4}': the `= e' rule with e being `{4}'.  Indistinguishable from `{4}' written directly.
static_assert(default_initializer_of(^^S::eq_braced) == ^^{ {4} });
static_assert(default_initializer_of(^^S::empty_braces) == ^^{ {} });
static_assert(default_initializer_of(^^S::macro) == ^^{ 7 });
static_assert(default_initializer_of(^^S::str) == ^^{ "ab" "cd" });
static_assert(default_initializer_of(^^S::uses_later) == ^^{ later * 2 });
static_assert(default_initializer_of(^^S::bits) == ^^{ 5 });         // not the width
static_assert(default_initializer_of(^^S::arr) == ^^{ {1, 2} });
static_assert(default_initializer_of(^^S::tmpl) == ^^{ std::pair<int, int>(1, 2) });
static_assert(default_initializer_of(^^S::fp) == ^^{ [](int v) { return v + 1; } });

// Reached through nonstatic_data_members_of as well.
consteval int count_with_initializer(std::meta::info cls) {
  int n = 0;
  for (auto m : nonstatic_data_members_of(cls, std::meta::access_context::unchecked()))
    if (has_default_member_initializer(m) && !default_initializer_of(m).empty()) ++n;
  return n;
}
static_assert(count_with_initializer(^^S) == 11);

// Available as soon as the member is declared, before the class is complete.
struct Early {
  int a = 1 + 1;
  static constexpr auto toks = default_initializer_of(^^a);
};
static_assert(Early::toks == ^^{ 1 + 1 });
