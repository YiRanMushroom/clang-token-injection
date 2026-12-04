// Converted from gcc/testsuite/g++.dg/token-injection/bracketless-neg-receiver.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fproc-macro -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// clang: Clang's wording for the undeclared name.
// obj.name! where the object is erroneous: no ICE (combination test,
// 2026-12-02).
#include <meta>
struct N { int v; static constexpr auto getter = ^^{ v }; };
static_assert(undeclared_name.getter! == 4);	// expected-error {{use of undeclared identifier 'undeclared_name'}}
decltype(auto) mk();
// clang: Clang's wording.
static_assert(mk().getter! == 4);	// expected-error {{function 'mk' with deduced return type cannot be used before it is defined}}
