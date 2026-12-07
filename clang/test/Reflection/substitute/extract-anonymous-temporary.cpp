// RUN: %clang_cc1 -std=c++26 -freflection -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++26 -freflection -fsyntax-only -verify %s -fexperimental-new-constant-interpreter
// expected-no-diagnostics

// extract of a member of an anonymous union or struct gives a pointer to a
// member of the class around it; extract through a reference bound to a
// temporary whose lifetime the reference extends reads the temporary.

#include <meta>

using std::meta::extract;

struct U {
  int k;
  union { int a; float f; };
  struct { int b; struct { int c; }; };
};
constexpr auto pa = extract<int U::*>(^^U::a);
constexpr auto pb = extract<int U::*>(^^U::b);
constexpr auto pc = extract<int U::*>(^^U::c);
static_assert(pa == &U::a && pb == &U::b && pc == &U::c);
constexpr U u{1, {2}, {3, {4}}};
static_assert(u.*pa == 2 && u.*pb == 3 && u.*pc == 4);

struct S { int a; int b; };
constexpr const S &r = S{5, 6};
constexpr S s = extract<S>(^^r);
static_assert(s.a == 5 && s.b == 6);
constexpr S s2 = extract<S>(object_of(^^r));
static_assert(s2.b == 6);
