// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -verify %s
//
// An error in the expansion of an operator macro: the note names the kind of
// macro (an operator macro's call has no name at its site), not an empty
// macro name.
#include <meta>
using seq = std::meta::token_sequence;

struct W { int v; };
consteval seq half_impl(seq l, seq) { return ^^{ (\(l)).v + }; }
consteval operator-(W, W) = half_impl;
int c = (W{1} - W{2}) 3; // expected-note {{in expansion of an operator macro}}
// expected-error@* {{expected expression}}
