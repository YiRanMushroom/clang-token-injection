// Converted from gcc/testsuite/g++.dg/token-reflections/default-argument-redecl.C by dg2lit.py
// XFAIL: *
// clang: needs the token reflection functions (T7-REC).
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -ftoken-reflections -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// project extension X1 — default arguments added by later redeclarations

#include <meta>

void f(int a, int b);

consteval std::meta::info parm(std::meta::info fn, int i) { return parameters_of(fn)[i]; }
consteval bool has_none(std::meta::info p) {
  try { (void)default_argument_of(p); return false; }
  catch (const std::meta::exception&) { return true; }
}
static_assert(has_none(parm(^^f, 1)));

void f(int a, int b = 7);
static_assert(default_argument_of(parm(^^f, 1)) == ^^{ 7 });
static_assert(has_none(parm(^^f, 0)));

void f(int a = 6, int b);
static_assert(default_argument_of(parm(^^f, 0)) == ^^{ 6 });
static_assert(default_argument_of(parm(^^f, 1)) == ^^{ 7 });

// A reflection of the parameter taken before the definition still works after it.
constexpr auto early = parm(^^f, 0);

void f(int a, int b) {}      // the definition repeats neither
static_assert(default_argument_of(parm(^^f, 0)) == ^^{ 6 });
static_assert(default_argument_of(parm(^^f, 1)) == ^^{ 7 });
static_assert(default_argument_of(early) == ^^{ 6 });

template <class T> T g(T a, T b = T());
template <class T> T g(T a, T b) { return a + b; }
static_assert(default_argument_of(parm(^^g<int>, 1)) == ^^{ T() });
