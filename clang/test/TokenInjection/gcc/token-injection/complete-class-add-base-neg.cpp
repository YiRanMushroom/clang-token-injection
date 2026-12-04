// Converted from gcc/testsuite/g++.dg/token-injection/complete-class-add-base-neg.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// add_base on a complete class is an error with a note that the class is
// complete since its definition.

#include <meta>
using namespace std::meta;

struct Base { int b; };
struct S { int s; };			// expected-note {{'S' is complete since its definition}}
consteval { add_base (^^S, ^^Base); }	// expected-error {{could not evaluate consteval block}} expected-note@*:* {{cannot add a base to 'S': class is already complete}}
