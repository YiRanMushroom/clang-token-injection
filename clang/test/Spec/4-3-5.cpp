// recon/spec/behavior.md 4.3, example 5: values are copied. A reference
// parameter needs a translate_wire; a reference cannot be returned.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify %s

#include <meta>
#include <vector>
using namespace std::meta;
// expected-note@*:* 0+ {{}}
@wire struct shape { double w, h; };

@native_consteval consteval double len(const shape&);               // expected-error {{cannot pass argument of type 'const shape &' to native function 'len'}}
@native_consteval consteval int& first(std::vector<int>);           // expected-error {{cannot return value of type 'int &' from native function 'first'}}
@native_consteval consteval std::vector<int> filled();              // OK
