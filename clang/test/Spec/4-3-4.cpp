// recon/spec/behavior.md 4.3, example 4: what @native_consteval requires.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify %s

#include <meta>
using namespace std::meta;
// expected-note@*:* 0+ {{}}
@wire struct shape { double w, h; };

@native_consteval consteval void* p(int*);                          // expected-error {{the return type 'void *' is a pointer: a pointer cannot be returned}} expected-error {{the parameter type 'int *' is a pointer: it crosses only through std::meta::translate_wire<int *>, which is not defined}}
@native_consteval consteval double bad(shape) { return 0; }         // expected-error {{the function must be declared without a body}} expected-error {{}}
