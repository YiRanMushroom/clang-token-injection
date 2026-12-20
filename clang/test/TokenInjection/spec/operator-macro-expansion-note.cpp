// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -verify %s
//
// An error in the expansion of an operator macro: the note names the operator
// macro by its operator, as it is declared; a macro call name!(...) by its
// name.
#include <meta>
using seq = std::meta::token_sequence;

struct W { int v; };
consteval seq half_impl(seq l, seq) { return ^^{ (\(l)).v + }; }
consteval operator-(W, W) = half_impl;
int c = (W{1} - W{2}) 3; // expected-note {{in expansion of operator macro 'operator-'}}
// expected-error@* {{expected expression}}

consteval operator<<=(W, W) = half_impl;
int d = (W{1} <<= W{2}) 3; // expected-note {{in expansion of operator macro 'operator<<='}}
// expected-error@* {{expected expression}}

consteval seq sub_impl(seq o, seq) { return ^^{ (\(o)).v * }; }
consteval operator[](W, W) = sub_impl;
int e = (W{1}[W{2}]) 3; // expected-note {{in expansion of operator macro 'operator[]'}}
// expected-error@* {{expected expression}}

consteval seq bad_impl(seq, seq) { return ^^{ (1 + ) }; }
consteval bad!(...) = bad_impl;
int f = bad!(x); // expected-note {{in expansion of macro 'bad'}}
// expected-error@* {{expected expression}}
