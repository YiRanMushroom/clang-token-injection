// RUN: %clang_cc1 -std=c++26 -freflection -fsyntax-only -verify %s -fexperimental-new-constant-interpreter
// expected-no-diagnostics

// extract<T&> of an object reflection of a global that is not usable in
// constant expressions designates it as its address does (metalib
// misc_test.cpp:83; GCC fork accepts).

#include <meta>

int gv;
struct S { int a; } gs;
constexpr int cgv = 4;
consteval int *p0() { return &std::meta::extract<int &>(std::meta::reflect_object(gv)); }
static_assert(p0() == &gv);
consteval int *p1() { return &std::meta::extract<int &>(std::meta::object_of(^^gv)); }
static_assert(p1() == &gv);
consteval int *p2() { return &std::meta::extract<int &>(std::meta::reflect_object(gs.a)); }
static_assert(p2() == &gs.a);
consteval const int *p3() { return &std::meta::extract<const int &>(std::meta::reflect_object(cgv)); }
static_assert(p3() == &cgv);
