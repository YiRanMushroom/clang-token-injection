// recon/spec/behavior.md 1.6, example 1: token reflections: default arguments, bodies, default member initializers.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -Xclang -ftoken-reflections -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

#include <meta>
using namespace std::meta;
using seq = token_sequence;

int compute(int x, int y = 10) { int r = x * y; return r + 1; }
static_assert(default_argument_of(parameters_of(^^compute)[1]) == ^^{ 10 });          // OK
constexpr auto e0 = default_argument_of(parameters_of(^^compute)[0]);                 // expected-error {{parameter has no default argument written in this translation unit}}
static_assert(body_tokens_of(function_body_of(^^compute)) == ^^{ { int r = x * y; return r + 1; } }); // braces included
struct D { int a = 5; D() : a(1) { } void h(); void g() = delete; };
static_assert(default_initializer_of(^^D::a) == ^^{ 5 });                             // OK
constexpr auto e1 = function_body_of(^^D::h);        // expected-error {{function has no body written in this translation unit}}
constexpr auto e2 = function_body_of(^^D::g);        // expected-error {{function has no body written in this translation unit}}

struct E {
  int f() { return 1; }
  consteval { auto b = function_body_of(^^E::f); }   // OK: visible as soon as the member has been written,
  consteval { auto c = function_body_of(^^E::g); }   // expected-error 1+ {{}}
  int g() { return 2; }                              // error (exception) on the line above: g is not declared yet
};

template <class T> T twice(T t) { return t + t; }
static_assert(body_tokens_of(function_body_of(^^twice<int>)) == ^^{ { return t + t; } });  // OK: the pattern as written
