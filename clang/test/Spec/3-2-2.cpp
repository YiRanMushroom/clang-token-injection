// recon/spec/behavior.md 3.2, example 2: without @std::meta::macro the function is only a function.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify %s

#include <meta>
using seq = std::meta::token_sequence;
using namespace std::meta;

consteval seq plain(seq, seq) { return ^^{ 0 }; }
int a = plain!(1);                   // expected-error {{there is no macro 'plain!'}}
