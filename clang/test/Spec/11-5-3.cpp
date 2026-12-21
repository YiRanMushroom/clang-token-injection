// recon/spec/archive/behavior-restrictive.md 11.5, example 3: discard is not available for a namespace or a
// specialization.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

#include <meta>
using namespace std::meta;

consteval decorator_result dis(info) { return discard(); }

@dis namespace ns { }                // expected-error {{'discard' cannot take away a namespace}}

// The case the comment names with "also":
template <class T> struct TS { };
template <> @dis struct TS<int> { };         // expected-error {{'discard' cannot take away a specialization}}
