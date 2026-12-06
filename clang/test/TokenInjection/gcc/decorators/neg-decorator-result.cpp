// Converted from gcc/testsuite/g++.dg/decorators/neg-decorator-result.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// Structured decorator results: errors.

#include <meta>

using namespace std::meta;

consteval decorator_result members(info) { return add_members(^^{ int y; }); }
@members int f(); // expected-error {{'add_members' applies to the definition of a class}}

consteval decorator_result bad_then(info) { return add_members(^^{ int z; }); }
consteval decorator_result run_bad(info) { return on_finalize(^^bad_then); }
@run_bad int g(); // expected-error {{'add_members' applies to the definition of a class}}

// Templates: add_members on a function template.  define_outside from a
// decorator of a specialization is allowed (user decision of 2026-12-02).
@members template <class T> T ft(T); // expected-error {{'add_members' applies to the definition of a class}}
consteval decorator_result out(info) { return define_outside(^^{ int o; }); }
template <class T> @out struct Q { T v; };
Q<int> q;
int use_o = o;
