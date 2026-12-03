// Converted from gcc/testsuite/g++.dg/token-reflections/default-initializer-neg.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -ftoken-reflections -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// project extension X1 — default_initializer_of throws when the member has no initializer or is not a non-static data member

#include <meta>

struct S {
  int none;
  int with = 1;
  static constexpr int stat = 2;
  static inline int stat_inline = 3;
  void f(int p = 4);
};
int global = 5;

consteval bool throws(std::meta::info r) {
  try { (void)default_initializer_of(r); return false; }
  catch (const std::meta::exception&) { return true; }
}

static_assert(!throws(^^S::with));
static_assert(throws(^^S::none));
// DECIDED: static data members and namespace-scope variables are rejected.
static_assert(throws(^^S::stat));
static_assert(throws(^^S::stat_inline));
static_assert(throws(^^global));
static_assert(throws(parameters_of(^^S::f)[0]));
static_assert(throws(^^S));
static_assert(throws(^^S::f));

// clang: an escaping exception is the error of the constant expression (the
// initializer of the constexpr variable); the uncaught exception is a note.
constexpr auto t = default_initializer_of(^^S::none);   // expected-error {{must be initialized by a constant expression}} expected-note@*:* {{uncaught exception}}
