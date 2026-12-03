// Converted from gcc/testsuite/g++.dg/decorators/annotate-neg.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// std::meta::annotate errors: outside an evaluation that may have effects, a first argument that is not an annotatable entity, a second argument that is not a value

#include <meta>

using namespace std::meta;

struct tag { int v; };
struct U { };

constexpr bool b1 = (annotate(^^U, reflect_constant(tag{1})), true);  // expected-error {{not evaluated from 'consteval' block}}
consteval { annotate(^^int, reflect_constant(tag{1})); }  // expected-error {{does not represent a class, enumeration}}
consteval { annotate(^^U, ^^int); }  // expected-error {{does not represent a value}}
