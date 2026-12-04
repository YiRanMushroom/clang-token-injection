// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-new-constant-interpreter -fsyntax-only \
// RUN:   -Xclang -verify %s
// expected-no-diagnostics

// std::meta::has_definition of reflections reached through the metafunctions
// that return a vector (the rest is in has-definition-is-inline.cpp): a direct
// base class relationship and a function parameter are not entities with
// definitions, so has_definition throws, as in the GCC fork's
// g++.dg/decorators/has-definition-entities.C.

#include <meta>

using info = std::meta::info;
using namespace std::meta;

consteval bool throws(info r) {
  try { (void) has_definition(r); } catch (std::meta::exception &) { return true; }
  return false;
}

struct Base { };
struct Derived : Base { };
static_assert(throws(bases_of(^^Derived, access_context::unchecked())[0]));
void pf(int a);
static_assert(throws(parameters_of(^^pf)[0]));
