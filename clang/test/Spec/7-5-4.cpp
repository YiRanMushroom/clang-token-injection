// recon/spec/behavior.md 7.5, example 4: what cannot be decorated.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify %s

#include <meta>
using namespace std::meta;

consteval decorator_result same(info target) { return keep(); }
namespace M { void f(); }
namespace N { }
template <class T> struct X { };

auto l = @same [] { return 1; };     // expected-error {{unexpected '@'}}
@same struct { } a;                  // expected-error {{a decorated declaration must declare a single entity}}
@same struct S2 { } s2;              // expected-error {{a decorated declaration must declare a single entity}}
@same typedef struct { } TS;         // expected-error {{a decorated declaration must declare a single entity}}
@same using M::f;                    // expected-error {{a using-declaration cannot be decorated}}
@same using namespace N;             // expected-error {{a using-directive cannot be decorated}}
@same template struct X<int>;        // expected-error {{an explicit instantiation cannot be decorated}}
@same static_assert(true);           // expected-error {{a static_assert-declaration cannot be decorated}}
