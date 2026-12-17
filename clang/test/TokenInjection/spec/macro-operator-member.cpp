// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

// Spec 3.5, 3.6: no macro has an implicit object; every operand of an
// operator macro is a written parameter. An operator macro is found by the
// scopes around the expression and through the operand types, so it is
// declared at namespace scope or as a friend; in a class without 'friend' it
// is an error. A non-operator macro in a class is like a static member
// function.
#include <meta>
using seq = std::meta::token_sequence;
using namespace std::meta;

consteval seq sub_v(seq l, seq r) { return ^^{ ((\(l)).v - (\(r)).v) }; }
consteval seq idx_v(seq l, seq) { return ^^{ ((\(l)).v + 100) }; }
consteval seq call_v(seq l, seq) { return ^^{ ((\(l)).v + 200) }; }
consteval seq one(seq, seq) { return ^^{ 1 }; }

struct V {
  int v;
  friend consteval operator-(const V &, const V &) = sub_v;  // found for a - b
  friend consteval operator[](const V &, ...) = idx_v;       // found for a[...]
  friend consteval operator()(const V &, ...) = call_v;      // found for a(...)
};
constexpr V a{7}, b{2};
static_assert(a - b == 5);
static_assert(a[from 1 to 3] == 107);      // the tokens are not parsed
static_assert(a(any tokens here) == 207);

// Without 'friend': an error, whatever the parameters.
struct W {
  consteval operator*(W) = one;             // expected-error {{operator macro 'operator*' declared in a class must be a friend}}
  consteval operator+(W, W) = one;          // expected-error {{operator macro 'operator+' declared in a class must be a friend}}
  consteval operator[](W, ...) = one;       // expected-error {{operator macro 'operator[]' declared in a class must be a friend}}
  consteval operator[](this const W &, ...) = one; // expected-error {{operator macro 'operator[]' declared in a class must be a friend}}
};

// A non-operator macro in a class: like a static member function, named
// through the class; its parameters are exactly the ones written.
consteval seq twice(seq, seq a) { return ^^{ (2 * (\(a))) }; }
struct S {
  consteval make!(int) = twice;
};
static_assert(S::make!(21) == 42);
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
