// recon/spec/behavior.md 7.3, example 4: one decorated declaration, one declarator.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify %s

#include <meta>
using namespace std::meta;

consteval decorator_result same(info target) { return keep(); }

@same int x, y;                // expected-error {{a decorated declaration must declare a single entity}}
