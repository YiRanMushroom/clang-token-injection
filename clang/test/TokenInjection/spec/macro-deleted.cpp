// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify %s
//
// A macro declaration may be deleted. A deleted declaration takes part in
// choosing like any other; a call that chooses it is an error.
#include <meta>
using seq = std::meta::token_sequence;
consteval seq one_impl(seq, seq) { return ^^{ 1 }; }

consteval pick!(long) = one_impl;
consteval pick!(int) = delete; // expected-note 2 {{'pick!' has been explicitly marked deleted here}}
static_assert(pick!(1L) == 1);
int a = pick!(1); // expected-error {{the chosen declaration of 'pick!' is deleted}}
// It is chosen, not skipped: 'long' would accept the argument.
int b = pick!('c'); // expected-error {{the chosen declaration of 'pick!' is deleted}}

// The other forms of declaration.
consteval raw!(...) = delete; // expected-note {{'raw!' has been explicitly marked deleted here}}
int c = raw!(1 2 3); // expected-error {{the chosen declaration of 'raw!' is deleted}}
consteval Plain(...) = delete; // expected-note 2 {{'Plain' has been explicitly marked deleted here}}
int d = Plain 0; // expected-error {{the chosen declaration of 'Plain' is deleted}}
int e = Plain!(); // expected-error {{the chosen declaration of 'Plain' is deleted}}

struct S {
  consteval member!(int) = delete; // expected-note {{'member!' has been explicitly marked deleted here}}
  consteval member!(long) = one_impl;
};
static_assert(S::member!(1L) == 1);
int f = S::member!(1); // expected-error {{the chosen declaration of 'member!' is deleted}}

int in_block() {
  consteval local!(int) = delete; // expected-note {{'local!' has been explicitly marked deleted here}}
  consteval local!(long) = one_impl;
  return local!(1L) + local!(1); // expected-error {{the chosen declaration of 'local!' is deleted}}
}

template <class T> struct Tmpl {
  consteval tm!(int) = delete; // expected-note {{'tm!' has been explicitly marked deleted here}}
};
int g = Tmpl<int>::tm!(1); // expected-error {{the chosen declaration of 'tm!' is deleted}}

// An operator macro: a deleted one that is chosen is the error; the operator
// functions and the built-in meaning are not tried.
struct V { int v; operator int() const { return v; } };
consteval operator+(V, V) = delete; // expected-note {{candidate function has been explicitly deleted}}
int h = V{1} + V{2}; // expected-error {{overload resolution selected deleted operator '+'}}
struct W { int v; int operator[](int) const { return v; } };
consteval operator[](W, ...) = delete; // expected-note {{'operator[]' has been explicitly marked deleted here}}
int i = W{1}[2]; // expected-error {{the chosen declaration of 'operator[]' is deleted}}

// Without '!', the name of the class declares a deleted constructor.
struct Ctor {
  consteval Ctor(int) = delete; // expected-note {{'Ctor' has been explicitly marked deleted here}}
};
Ctor ctor(1); // expected-error {{call to deleted constructor of 'Ctor'}}
