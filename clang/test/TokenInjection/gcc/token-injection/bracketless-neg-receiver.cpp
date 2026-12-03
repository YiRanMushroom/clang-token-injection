// Converted from gcc/testsuite/g++.dg/token-injection/bracketless-neg-receiver.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fproc-macro -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// obj.name! where the object is erroneous: no ICE (combination test,
// 2026-12-02).
#include <meta>
struct N { int v; static constexpr auto getter = ^^{ v }; };
static_assert(undeclared_name.getter! == 4);	// expected-error {{'undeclared_name' was not declared}}
decltype(auto) mk();
static_assert(mk().getter! == 4);	// expected-error {{before deduction of 'auto'}}
