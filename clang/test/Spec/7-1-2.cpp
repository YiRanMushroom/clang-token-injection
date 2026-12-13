// recon/spec/behavior.md 7.1, example 2: a name whose overloads include both kinds of decorator
// (info and token sequence) is an error.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify %s

#include <meta>
using namespace std::meta;

consteval decorator_result both(info);
consteval decorator_result both(token_sequence);
@both int g();                 // expected-error {{the decorator names functions of both kinds}}
