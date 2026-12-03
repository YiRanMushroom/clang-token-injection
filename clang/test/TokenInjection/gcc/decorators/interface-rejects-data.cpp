// Converted from gcc/testsuite/g++.dg/decorators/interface-rejects-data.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// X2 decorators — a decorator can reject the open class (P0707 `interface` rule); the failure is reported at the decorator, and the class stays as written

#include <meta>

consteval std::meta::decorator_result no_data(std::meta::info cls) {
  if (not nonstatic_data_members_of(cls, std::meta::access_context::unchecked()).empty())
    throw "interfaces may not contain data";
  return std::meta::add_members(^^{ virtual int g() const = 0; });
}

@no_data struct Good {
  int f() const;
};
static_assert(is_abstract_type(^^Good));

@no_data struct Bad {       // expected-error {{uncaught exception}}
  int f() const;
  int data;
};

// After a failed decorator the class is as written, so that later uses do
// not cascade.
Bad* later_use = nullptr;  // dg2lit: was { dg-bogus "" }
static_assert(sizeof(Bad) == sizeof(int));
