// Converted from gcc/testsuite/g++.dg/token-injection/macro-qualified-name.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fproc-macro -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// P4380R1 §3, project form (raw-token macro) — invoking a macro through a qualified name: ns::name!(...)
// Every invocation in the paper uses a simple identifier (or `obj.name!`,
// §3.10).  PROJECT DESIGN (milestones-r1.md, M4): the name before `!`
// names an ordinary consteval function, so a nested-name-specifier works with
// ordinary qualified lookup, also `Class::name!(args)` for a static member
// function.  `obj.name!(args)` is the receiver form (M7, m7/): there the
// name must be a simple identifier.

#include <meta>

consteval auto one(std::meta::token_sequence, std::meta::token_sequence) -> std::meta::token_sequence { return ^^{ 1 }; } consteval one!(...) = one;

namespace lib {
  consteval auto one(std::meta::token_sequence, std::meta::token_sequence) -> std::meta::token_sequence { return ^^{ 11 }; } consteval one!(...) = one;
  consteval auto twice(std::meta::token_sequence, std::meta::token_sequence e) -> std::meta::token_sequence { return ^^{ ((\(e)) * 2) }; } consteval twice!(...) = twice;
  namespace inner { consteval auto two(std::meta::token_sequence, std::meta::token_sequence) -> std::meta::token_sequence { return ^^{ 2 }; } consteval two!(...) = two; }
  inline namespace v1 { consteval auto three(std::meta::token_sequence, std::meta::token_sequence) -> std::meta::token_sequence { return ^^{ 3 }; } consteval three!(...) = three; }
}
namespace alias = lib::inner;

static_assert(lib::one!() == 11);
static_assert(::lib::one!() == 11);
static_assert(::one!() == 1);
static_assert(lib::inner::two!() == 2);
static_assert(alias::two!() == 2);
static_assert(lib::three!() == 3);          // through the inline namespace
static_assert(lib::twice!(20 + 1) == 42);

// All three bracket kinds, and statement / declaration position.
static_assert(lib::twice![4] == 8);
static_assert(lib::twice!{4} == 8);
namespace lib { consteval auto decl(std::meta::token_sequence, std::meta::token_sequence d) -> std::meta::token_sequence { return ^^{ constexpr \(d); }; } consteval decl!(...) = decl; }
lib::decl!(int q = 5);
static_assert(q == 5);
constexpr int f() {
  lib::decl!(int r = 6);
  return r;
}
static_assert(f() == 6);

// Qualified lookup rules apply.
constexpr int a = lib::two!();        // expected-error {{}}  qualified lookup does not look in inner
constexpr int b = lib::missing!();    // expected-error {{}}
constexpr int c = nowhere::one!();    // expected-error {{}}

// DECISION NEEDED: forms of a qualified macro name beyond namespace::name and Class::name.
// Not decided by the project rules: a function template named with explicit
// template arguments (`ns::name<int>!()`, see neg-not-a-macro.C), a
// `template` disambiguator, a dependent qualifier (`T::name!()` inside a
// template, where lookup has to wait for instantiation although the arguments
// are plain tokens), and a decltype-specifier qualifier.  Assumed: the first
// is an error; the others are not tested here.
constexpr int d = lib::one<int>!();   // expected-error {{}}
