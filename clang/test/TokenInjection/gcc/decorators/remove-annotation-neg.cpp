// Converted from gcc/testsuite/g++.dg/decorators/remove-annotation-neg.C by dg2lit.py
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fmetaclass -fsyntax-only -verify -verify-ignore-unexpected=note %s
// std::meta::remove of annotations, errors (ported from deannotate-neg.C):
// outside an evaluation that may have effects, a reflection that is neither
// an annotation nor a member of a class, a value.

#include <meta>

using namespace std::meta;

struct tag { int v; };
struct [[=tag{1}]] U { };

constexpr bool b1 = (remove(annotations_of(^^U)[0]), true);  // expected-error {{'remove' not evaluated from 'consteval' block}}
consteval { remove(^^int); }  // expected-error {{needs a reflection of an annotation or of a member of a class}}
consteval { remove(reflect_constant(tag{1})); }  // expected-error {{needs a reflection of an annotation or of a member of a class}}
