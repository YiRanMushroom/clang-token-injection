// Converted from gcc/testsuite/g++.dg/decorators/adv-finalize-names.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass -fsyntax-only -Xclang -verify %s
// recon/spec/behavior.md 15.1: a name the class already has may be added
// again by on_finalize, for instance as another overload, or hiding a member
// of a base.
// expected-no-diagnostics

#include <meta>
using namespace std::meta;

consteval void add_int(info c) { queue_injection(c, ^^{ constexpr int f(int) const { return 1; } }); }
consteval decorator_result fin(info) { return on_finalize(^^add_int); }

struct T1 { constexpr long f(long) const { return 2; } };
@fin struct T2 : T1 { };
static_assert(T2{}.f(1L) == 1);          // the added f hides T1::f

@fin struct T3 { constexpr long f(long) const { return 2; } };
static_assert(T3{}.f(1) == 1);           // another overload
static_assert(T3{}.f(1L) == 2);

struct Outer {
  @fin struct Inner { constexpr long f(long) const { return 2; } };
};
static_assert(Outer::Inner{}.f(1) == 1);

// Two overloads of a new name in one addition.
consteval void add_g(info c) { queue_injection(c, ^^{ constexpr int g(int) const { return 1; } constexpr int g(long) const { return 2; } }); }
consteval decorator_result fin_g(info) { return on_finalize(^^add_g); }
@fin_g struct T4 { };
static_assert(T4{}.g(1) == 1);
