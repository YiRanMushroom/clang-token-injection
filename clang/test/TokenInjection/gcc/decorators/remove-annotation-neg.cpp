// Converted from gcc/testsuite/g++.dg/decorators/remove-annotation-neg.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// std::meta::remove of annotations, errors (ported from deannotate-neg.C):
// outside an evaluation that may have effects, a reflection that is not an
// annotation (a type, a value).

#include <meta>

using namespace std::meta;

struct tag { int v; };
struct [[=tag{1}]] U { };

constexpr bool b1 = (remove(annotations_of(^^U)[0]), true);  // expected-error {{'remove' not evaluated from 'consteval' block}}
consteval { remove(^^int); }  // expected-error {{needs a reflection of an annotation}}
consteval { remove(reflect_constant(tag{1})); }  // expected-error {{needs a reflection of an annotation}}
