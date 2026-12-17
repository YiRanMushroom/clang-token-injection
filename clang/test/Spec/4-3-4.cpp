// recon/spec/behavior.md 4.3, example 4: what @native_consteval requires.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify %s

#include <meta>
using namespace std::meta;
// expected-note@*:* 0+ {{}}
@wire struct shape { double w, h; };

@native_consteval consteval void* p(int*);                          // expected-error {{cannot return value of type 'void *' from native function 'p'}} expected-error {{cannot pass argument of type 'int *' to native function 'p'}}
@native_consteval consteval double bad(shape) { return 0; }         // expected-error {{decorator 'native_consteval' requires a function declared without a body}}
