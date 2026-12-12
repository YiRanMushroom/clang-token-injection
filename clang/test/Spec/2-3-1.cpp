// recon/spec/behavior.md 2.3, example 1: a block in a class body may inject any kind of member.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

#include <meta>
using namespace std::meta;
using seq = token_sequence;

struct C {
  T early;                             // expected-error {{unknown type name 'T'}}
                                       //   what comes before it (the ordinary C++ rule)
  int body() { return f() + T{}; }     // OK: function bodies are parsed when the class is complete

  consteval { queue_injection(^^{ using T = int;  int f() { return 1; }  int data;  virtual void v(); }); }

  T late;                              // OK
};

static_assert(__is_same(C::T, int) && __is_same(decltype(C::late), int) && __is_same(decltype(C::data), int));
static_assert(__is_polymorphic(C));
static_assert(__is_same(decltype(&C::f), int (C::*)()));
