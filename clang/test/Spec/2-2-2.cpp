// recon/spec/behavior.md 2.2, example 2: the first argument of queue_injection(target, tokens) must be a namespace.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

#include <meta>
using namespace std::meta;
using seq = token_sequence;

consteval { queue_injection(^^int, ^^{ int x; }); }   // expected-error {{}}
struct Done { };
consteval { queue_injection(^^Done, ^^{ int x; }); }  // expected-error {{}}
