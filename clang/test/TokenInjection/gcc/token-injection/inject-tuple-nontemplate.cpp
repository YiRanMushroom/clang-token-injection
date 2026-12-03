// Converted from gcc/testsuite/g++.dg/token-injection/inject-tuple-nontemplate.C by dg2lit.py
// XFAIL: *
// clang: needs entity tokens that designate their entity where injected tokens are parsed (T1-ENTITY).
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// P4380R1 §2 — the Tuple storage example, without the template (example from P3294R2 §4.7)

#include <cstddef>
#include <meta>
#include <type_traits>

struct Empty {};

struct Tuple3 {
  consteval {
    std::meta::info types[] = {^^int, ^^Empty, ^^double};
    for (std::size_t i = 0; i != 3; ++i) {
      queue_injection(^^{ [[no_unique_address]] \(types[i]) \(std::meta::id("_", i)); });
    }
  }
};

static_assert(std::is_same_v<decltype(Tuple3::_0), int>);
static_assert(std::is_same_v<decltype(Tuple3::_1), Empty>);
static_assert(std::is_same_v<decltype(Tuple3::_2), double>);
static_assert(std::is_aggregate_v<Tuple3>);
static_assert(nonstatic_data_members_of(^^Tuple3, std::meta::access_context::unchecked()).size() == 3);

struct Plain { int a; double c; };
static_assert(sizeof(Tuple3) == sizeof(Plain));   // [[no_unique_address]] took effect

constexpr Tuple3 t{1, {}, 2.5};
static_assert(t._0 == 1 && t._2 == 2.5);
