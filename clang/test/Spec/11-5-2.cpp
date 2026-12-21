// recon/spec/archive/behavior-restrictive.md 11.5, example 2: a discarded member that is part of the layout is
// removed when the member list ends: C has one member, y; D declares no f and B::f is the final overrider.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -fsyntax-only -Xclang -verify %s
// expected-no-diagnostics

#include <meta>
using namespace std::meta;

consteval decorator_result dis(info) { return discard(); }

struct C { @dis int data; int y; };  // C has one member, y; sizeof(C) == sizeof(int)
static_assert(sizeof(C) == sizeof(int));
static_assert(nonstatic_data_members_of(^^C, access_context::unchecked()).size() == 1);

struct B { constexpr virtual int f() const { return 1; } };
struct D : B { @dis constexpr int f() const override { return 2; } };   // D declares no f; B::f is the final overrider
static_assert(D{}.f() == 1);
