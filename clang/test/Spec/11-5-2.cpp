// recon/spec/behavior.md 11.5, example 2: discard is not available for a non-static data member or a namespace.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

#include <meta>
using namespace std::meta;

consteval decorator_result dis(info) { return discard(); }

struct C { @dis int data; };         // expected-error {{'discard' cannot take away a non-static data member}} (also: virtual functions,
                                     //   anonymous unions)
@dis namespace ns { }                // expected-error {{'discard' cannot take away a namespace}}

// The cases the comments name with "also":
struct C2 { @dis virtual void vf(); };       // expected-error {{'discard' cannot take away a virtual function}}
struct C3 { @dis union { int a; }; };        // expected-error {{'discard' cannot take away an anonymous union}}
template <class T> struct TS { };
template <> @dis struct TS<int> { };         // expected-error {{'discard' cannot take away a specialization}}
