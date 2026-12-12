// recon/spec/behavior.md 2.1, example 5: queue_injection may be called only while a consteval block is evaluated.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

#include <meta>
using namespace std::meta;
using seq = token_sequence;

consteval void helper() { queue_injection(^^{ int from_helper; }); }
consteval { helper(); }                            // OK
constexpr int bad = (helper(), 0);                 // expected-error {{must be initialized by a constant expression}}

int *use_from_helper = &from_helper;
