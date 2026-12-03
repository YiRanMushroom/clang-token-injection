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
// RUN: %clang_cc1 -std=c++26 -freflection -fsyntax-only -verify %s -fexperimental-new-constant-interpreter
//
// Splices in nested-name-specifiers, namespace alias definitions and
// using-directives (R2B-NNS). Adapted from bloomberg/clang-p2996
// (clang/test/Reflection/splice-namespaces.cpp, as in
// brevzin/llvm-project@954c3dae); the dependent namespace alias is in
// splice-namespace-alias-dependent.cpp; the dependent, class and error cases
// are ours, with the GCC fork's behaviour.

using info = decltype(^^int);

int global_decl;

constexpr int x = 1;

namespace myns {
  namespace inner { int y; constexpr int z = 3; }
  constexpr int x = 2;
  struct C { static constexpr int w = 5; enum E { e1 = 7 }; };
}  // namespace myns

                                 // ===========
                                 // idempotency
                                 // ===========

namespace idempotency {
namespace inner {
  constexpr int x = 3;
}  // namespace inner

static_assert(&[:^^:::]::global_decl == &::global_decl);
static_assert(&[:^^idempotency:]::inner::x == &inner::x);
static_assert(&[:^^inner:]::x == &inner::x);
}  // namespace idempotency

                                   // ======
                                   // in_nns
                                   // ======

namespace in_nns {
namespace Alias = ::idempotency::inner;

constexpr info r_global = ^^::;
constexpr info r_myns = ^^::myns;
constexpr info r_alias = ^^Alias;

static_assert([:r_global:]::x == 1);
static_assert([:r_myns:]::x == 2);
static_assert([:r_alias:]::x == 3);
static_assert([:r_myns:]::inner::z == 3);
static_assert([:^^myns::C:]::w == 5);
static_assert([:^^myns::C::E:]::e1 == 7);
static_assert([:^^myns:]::C::E::e1 == 7);

// Splicing dependent reflection of a namespace in a nested name specifier.
template <info R> consteval int getX() { return [:R:]::x; }
static_assert(getX<r_myns>() == 2);
static_assert(getX<r_global>() == 1);
template <info R> consteval int getZ() { return [:R:]::inner::z; }
static_assert(getZ<r_myns>() == 3);
template <info R> consteval int getW() { return [:R:]::C::w; }
static_assert(getW<r_myns>() == 5);
template <info R> consteval int getW2() { return [:R:]::w; }
static_assert(getW2<^^myns::C>() == 5);
}  // namespace in_nns

                               // ==============
                               // in_alias_defns
                               // ==============

namespace in_alias_defns {
constexpr info r_global = ^^::;
constexpr info r_myns = ^^myns;

namespace Alias1 = [:r_myns:];
static_assert(Alias1::x == 2);

constexpr auto r_Alias1 = ^^Alias1;
namespace Alias2 = [:r_Alias1:];
static_assert(&myns::x == &Alias2::x);

namespace Alias3 = [:r_global:]::idempotency::inner;
static_assert(Alias3::x == 3);

void local() {
  namespace Alias4 = [:r_myns:]::inner;
  static_assert(Alias4::z == 3);
}
}  // namespace in_alias_defns

                             // ===================
                             // in_using_directives
                             // ===================

namespace in_using_directives {
namespace Alias = ::myns::inner;

constexpr info r_global = ^^::;
constexpr info r_myns = ^^myns;
constexpr info r_Alias = ^^Alias;
void test1() {
  using namespace [:r_global:]::idempotency;
  static_assert(inner::x == 3);
}
void test2() {
  using namespace [:r_myns:]::inner;
  static_assert(&y == &myns::inner::y);
}
void test3() {
  using namespace [:r_Alias:];
  static_assert(&y == &myns::inner::y);
}
}  // namespace in_using_directives

                                   // ======
                                   // errors
                                   // ======

namespace errors {
namespace A1 = [:^^:::]; // expected-error {{cannot splice the global namespace in a namespace alias definition}}
namespace A2 = [:^^int:]; // expected-error {{cannot splice a type reflection as a namespace}}
namespace A3 = [:^^myns::C:]; // expected-error {{cannot splice a type reflection as a namespace}}

void f() {
  using namespace [:^^:::]; // expected-error {{cannot splice the global namespace in a using-directive}}
  using namespace [:^^x:]; // expected-error {{cannot splice a declaration reflection as a namespace}}
}

template <info R> void g() {
  using namespace [:R:]; // expected-error {{splice in a using-directive cannot be dependent}}
}


int i1 = [:^^int:]::x; // expected-error {{is not a class, namespace, or enumeration}}
int i2 = [:^^x:]::y; // expected-error {{cannot splice a declaration reflection in a nested-name-specifier}}
int i3 = [:^^myns:]::nope; // expected-error {{no member named 'nope' in namespace 'myns'}}

template <info R> int dep() { return [:R:]::x; } // expected-error {{cannot splice a declaration reflection in a nested-name-specifier}}
int i4 = dep<^^x>(); // expected-note {{in instantiation of function template specialization}}
}  // namespace errors

                      // =============================
                      // dependent_using_declarations
                      // =============================

// A using-declaration at block scope through a dependent splice, which may
// designate a namespace (as GCC).
namespace dependent_using_declarations {
namespace N { struct S { int m = 3; }; int v; }
template <info ns> int g() { using typename [:ns:]::S; S s; return s.m; }
template <info ns> void k() { using [:ns:]::v; v = 1; }
int i = g<^^N>();
void h() { k<^^N>(); }
}  // namespace dependent_using_declarations
