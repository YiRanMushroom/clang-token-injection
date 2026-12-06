// Converted from gcc/testsuite/g++.dg/decorators/has-definition-together.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// A member decorator that widens `static int y;' to `static long y;'
// (std::meta::replace) breaks a definition outside the class.  Without a
// check the error comes at the definition; with std::meta::has_definition
// the decorator can require the definition to be in the declaration
// (`static inline int y;').

#include <meta>
#include <type_traits>

using info = std::meta::info;
using namespace std::meta;

consteval decorator_result widen(info m) {
  return replace(^^{ static long \(id(identifier_of(m))); });	// expected-note {{previous declaration as 'long int S::y'}}
}

// Without the check: the definition outside the class conflicts.
struct S {
  @widen static int y;
};
int S::y = 2;		// expected-error {{conflicting declaration 'int S::y'}}

// With the check.
consteval decorator_result widen_checked(info m) {
  if (!has_definition(m))
    throw "widen: the declaration and the definition must be together "
	  "(declare the member 'static inline')";
  return replace(^^{ static inline long \(id(identifier_of(m))) = 3; });
}

struct T {
  @widen_checked static int y;	// expected-error {{the declaration and the definition must be together}}
};

struct V {
  @widen_checked static inline int y = 3;
};
static_assert(std::is_same_v<decltype(V::y), long>);

// dg2lit: was { dg-prune-output "in 'constexpr' expansion" }
