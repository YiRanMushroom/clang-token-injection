// Converted from gcc/testsuite/g++.dg/token-reflections/default-argument-neg.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -ftoken-reflections -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// project extension X1 — default_argument_of throws std::meta::exception when there is no default argument, and for non-parameters

#include <meta>

void f(int a, int b = 1);
struct S { int m = 1; };

consteval std::meta::info parm(std::meta::info fn, int i) { return parameters_of(fn)[i]; }
consteval bool throws(std::meta::info r) {
  try { (void)default_argument_of(r); return false; }
  catch (const std::meta::exception&) { return true; }
}

static_assert(throws(parm(^^f, 0)));
static_assert(!throws(parm(^^f, 1)));
static_assert(throws(^^f));
static_assert(throws(^^int));
static_assert(throws(^^S::m));            // a member initializer is not a default argument
static_assert(throws(std::meta::info{}));

// An error when it escapes.
// clang: an escaping exception is the error of the constant expression (the
// initializer of the constexpr variable); the uncaught exception is a note.
constexpr auto t = default_argument_of(parm(^^f, 0));   // expected-error {{must be initialized by a constant expression}} expected-note@*:* {{uncaught exception}}

// A token sequence is not a reflection: a type error, not an exception.
constexpr auto u = default_argument_of(^^{ = 1 });      // expected-error {{}}
